"""Offline-only tests: mock debugger; no socket or game launch."""
import asyncio,contextlib,io,json,os,signal,subprocess,sys,tempfile,time,unittest
from pathlib import Path
from unittest.mock import patch
os.environ.setdefault('MPA5_TEST_OUTPUT',str(Path(__file__).resolve().parents[3]/'multiplayer/local/stage4d1/dissolution-acq/mock-verification'))
from test_acquire import FakeClient,scenario,ELF
import acquire as a
from journal import Journal,JournalList,StorageFull
OUT=a.LOCAL/'stage4d1/dissolution-acq/continuous-verification';OUT.mkdir(parents=True,exist_ok=True);(OUT/'.mpa-output').touch()

def prepared():
    p,f=scenario('quest-dissolution')
    p['targets']={n:t for n,t in p['targets'].items() if t['kind']=='event'}
    p['limits'].update(continuous=True,rolling=True,hits=1,samples=1,packets=2)
    return p,f

class ContinuousTests(unittest.TestCase):
    def test_no_deadline_or_hit_count_stop(self):
        p,f=prepared();now=[0];c=a.Capture(p,p['limits'],clock=lambda:now[0])
        now[0]=100000;c.hits=1000000;c.events=list(range(200));self.assertTrue(c.active())
    def test_all_packets_and_decisive_event_stream_before_finalization(self):
        async def run():
            with tempfile.TemporaryDirectory(dir=OUT) as tmp:
                sink=Journal(tmp,32*1024*1024);p,f=prepared();api=f.events[2:];regs=dict(f.events[0][1],s0=0x09010000,a0=0x8003,v1=0x8003)
                p['limits']['stop_pc']=0x0889a8f8;f.events=api*10+[(0x0889a8f8,regs,[])]
                r=await a.drive(f,p,ELF,p['limits'],run_id='offline',sink=sink)
                lines=[json.loads(l) for l in (Path(tmp)/'observations.jsonl').read_text().splitlines()]
                packets=[l for l in lines if l['kind']=='packet'];self.assertEqual(len(packets),10)
                self.assertEqual([r['value']['ordinal'] for r in packets],list(range(10)))
                self.assertEqual(len(r['acquisition']['records']),2)
                events=[json.loads(l) for l in (Path(tmp)/'events.jsonl').read_text().splitlines()]
                event=next(l['value'] for l in events if l['value'].get('event')=='room_error_branch' and 'quest_membership' in l['value'])
                self.assertEqual(event['branch_operands']['a0'],0x8003);self.assertIn('quest_membership',event)
                self.assertTrue(r['cleanup_confirmed']);self.assertFalse(f.points);self.assertFalse(f.stepping)
                sink.close();a.save(Path(tmp),r,storage_limit=sink.limit)
                self.assertLessEqual(sum(p.stat().st_size for p in Path(tmp).iterdir()),sink.limit)
        asyncio.run(run())
    def test_storage_exhaustion_and_disk_error_cleanup(self):
        async def run(mode):
            with tempfile.TemporaryDirectory(dir=OUT) as tmp:
                sink=Journal(tmp,32*1024*1024);p,f=prepared();original=sink.emit
                def emit(kind,value):
                    if kind=='packet':
                        if mode=='limit':raise StorageFull('storage limit reached')
                        raise OSError('simulated disk full')
                    return original(kind,value)
                sink.emit=emit
                r=await a.drive(f,p,ELF,p['limits'],sink=sink)
                self.assertEqual(r['status'],'incomplete');self.assertIn('storage' if mode=='limit' else 'disk full',r['stop_reason'])
                self.assertTrue(r['cleanup_confirmed']);self.assertFalse(f.points);self.assertFalse(f.stepping);sink.close()
        for mode in ['limit','disk']:asyncio.run(run(mode))
    def test_actual_journal_limit_and_bounded_event_tail(self):
        with tempfile.TemporaryDirectory(dir=OUT) as tmp:
            sink=Journal(tmp,Journal.RESERVE+500);tail=JournalList(sink,'event',2)
            for i in range(3):tail.append({'number':i})
            self.assertEqual(len(tail),2);self.assertEqual(len((Path(tmp)/'events.jsonl').read_text().splitlines()),3)
            with self.assertRaises(StorageFull):tail.append({'event':'decisive','data':'x'*1000})
            self.assertEqual(tail[-1]['event'],'decisive');sink.close()
    def test_prepaused_and_validation_failure_never_arm(self):
        for mode in ['paused','patch']:
            p,f=prepared()
            if mode=='paused':f.stepping=True
            else:f.wrong_code=True
            with tempfile.TemporaryDirectory(dir=OUT) as tmp:
                sink=Journal(tmp,32*1024*1024);r=asyncio.run(a.drive(f,p,ELF,p['limits'],sink=sink));sink.close()
                self.assertEqual(r['status'],'incomplete');self.assertFalse(f.points)
                if mode=='paused':self.assertTrue(f.stepping);self.assertEqual(f.resumes,0)
    def test_compact_context_and_absent_hall(self):
        async def run():
            f=FakeClient();ctx=await a.snapshot(f.read,compact=True)
            self.assertEqual(ctx['count'],2);self.assertEqual(len(ctx['roster'][0]['raw_hex']),400)
            f.put(a.old.PROFILE['lobby_pointer'],bytes(4));self.assertNotIn('count',await a.snapshot(f.read,compact=True))
            f.put(a.old.PROFILE['lobby_pointer'],(1).to_bytes(4,'little'))
            self.assertIn('context_unavailable',await a.snapshot(f.read,compact=True))
        asyncio.run(run())
    def test_cancel_with_own_stop_not_yet_forwarded(self):
        async def run():
            with tempfile.TemporaryDirectory(dir=OUT) as tmp:
                sink=Journal(tmp,32*1024*1024);p,f=prepared();f.events=[];first=[True]
                async def resume():
                    f.resumes+=1
                    if first[0]:
                        first[0]=False;f.stepping=True;f.pc=p['profile']['send_stub']
                    else:f.stepping=False
                f.resume=resume
                task=asyncio.create_task(a.drive(f,p,ELF,p['limits'],sink=sink))
                while first[0]:await asyncio.sleep(0)
                await asyncio.sleep(0);task.cancel();r=await task
                self.assertTrue(r['cleanup_confirmed']);self.assertFalse(f.stepping);self.assertFalse(f.points);sink.close()
        asyncio.run(run())

    def test_cli_filters_high_frequency_targets_without_connecting(self):
        with tempfile.TemporaryDirectory(dir=OUT) as tmp:
            out=Path(tmp)/'plan'
            args=['acquire.py','--continuous','--recipe','quest-dissolution','--port','54622','--game-version','1.01','--output',str(out)]
            with patch.object(a.AsyncClient,'connect',side_effect=AssertionError('no socket')),patch.object(sys,'argv',args),contextlib.redirect_stdout(io.StringIO()):a.main()
            p=json.loads((out/'plan.json').read_text());self.assertTrue(p['limits']['continuous']);self.assertIsNone(p['limits']['seconds'])
            self.assertTrue(all(t['kind']=='event' for t in p['targets'].values()))
    def test_jit_overlay_originals_and_real_patch_rejection(self):
        async def run():
            f=FakeClient();resolver=a.Resolver(ELF);r=resolver.inventory[0]
            raw=Path(r['binary']['path']).read_bytes();image=a.Overlay(raw,r['name']);load=int(r['load'],16);addr=int(r['text_start'],16)+64
            f.put(load,raw);f.put(addr,bytes.fromhex('01000068'))
            async def disasm(address,count):
                return {'lines':[{'type':'opcode','address':address+4*i,'addressSize':4,'encoding':int.from_bytes(image.read(address+4*i,4),'little')} for i in range(count)]}
            resolver.disasm=disasm
            self.assertEqual((await resolver.resolve(addr,f.read))['module']['sha256'],r['binary']['sha256'])
            f.put(addr,bytes.fromhex('00000000'))
            with self.assertRaises(ValueError):await resolver.resolve(addr,f.read)
        asyncio.run(run())
    def test_all_resident_observation_addresses_handle_jit(self):
        async def run():
            f=FakeClient();resolver=a.Resolver(ELF)
            async def disasm(address,count):
                return {'lines':[{'type':'opcode','address':address+4*i,'addressSize':4,'encoding':int.from_bytes(resolver.resident.read(address+4*i,4),'little')} for i in range(count)]}
            resolver.disasm=disasm
            points=[0x088B0240,0x088B0284,0x088B02C8,0x0889A88C,0x0889A8F8,0x0889C144,0x0889C1AC,0x0889C214,0x0889A828,0x0889A908,0x088AAFF4,0x088AAF4C,0x0889C518]
            for addr in points:
                original=resolver.resident.read(addr,4);f.put(addr,bytes.fromhex('01000068'))
                check=await resolver.check_resident(addr,f.read);self.assertFalse(check['raw_match'])
                f.put(addr,original)
        asyncio.run(run())

    def test_cleanup_uncertainty_is_reported_without_resuming(self):
        async def run():
            with tempfile.TemporaryDirectory(dir=OUT) as tmp:
                sink=Journal(tmp,32*1024*1024);p,f=prepared()
                # Failure at a stopped hit, then lost status access during cleanup.
                f.fail_at=0x09003000;original=f.status;calls=[0]
                async def status():
                    calls[0]+=1
                    if calls[0]>1:raise OSError('debugger disconnected')
                    return await original()
                f.status=status
                r=await a.drive(f,p,ELF,p['limits'],sink=sink)
                self.assertFalse(r['cleanup_confirmed']);self.assertTrue(f.stepping);self.assertFalse(f.points)
                self.assertTrue(any('uncertain' in e.get('reason','') for e in r['events']));sink.close()
        asyncio.run(run())

    def test_real_ctrl_c_subprocess_finalizes_and_cleans_mock(self):
        self.ctrl_c_case(False)
    def test_ctrl_c_during_connection_finalizes_without_arming(self):
        self.ctrl_c_case(True)
    def ctrl_c_case(self,connecting):
        with tempfile.TemporaryDirectory(dir=OUT) as tmp:
            out=Path(tmp)/'session';log=Path(tmp)/'stdout.txt'
            code='''import sys,contextlib,json,os,asyncio
from pathlib import Path
sys.path.insert(0,str(Path('multiplayer/tools/mpa5').resolve()))
from test_acquire import scenario
import acquire as a
p,f=scenario('quest-dissolution')
f.events=[]
@contextlib.asynccontextmanager
async def connected(**kw):
    try:
        if os.environ.get('MOCK_WAIT_CONNECT')=='1':
            print('CONNECTING MOCK',flush=True);await asyncio.sleep(3600)
        yield f
    finally:Path(out+'-cleanup.json').write_text(json.dumps({'points':len(f.points),'traces':len(f.trace_points),'stepping':f.stepping}))
a.AsyncClient.connect=connected
out=sys.argv[1]
sys.argv=['acquire.py','--live','--continuous','--allow-owned-resume','--recipe','quest-dissolution','--game-version','fixture','--port','54622','--output',out]
a.main()
'''
            with log.open('w') as stream:
                proc=subprocess.Popen([sys.executable,'-c',code,str(out)],cwd=a.ROOT,stdout=stream,stderr=subprocess.STDOUT,env=dict(os.environ,MOCK_WAIT_CONNECT='1' if connecting else '0'))
                try:
                    deadline=time.monotonic()+15
                    while ('CONNECTING MOCK' if connecting else 'RECORDING READY') not in log.read_text():
                        if proc.poll() is not None or time.monotonic()>deadline:self.fail(log.read_text())
                        time.sleep(.05)
                    proc.send_signal(signal.SIGINT);proc.wait(timeout=10)
                finally:
                    if proc.poll() is None:proc.kill();proc.wait()
            self.assertEqual(proc.returncode,0,log.read_text())
            r=json.loads((out/'manifest.json').read_text());self.assertTrue(r['cleanup_confirmed']);self.assertIn('Ctrl+C',r['stop_reason'])
            cleanup=json.loads(Path(str(out)+'-cleanup.json').read_text());self.assertEqual(cleanup,{'points':0,'traces':0,'stepping':False})
            self.assertIn('FINALIZED',log.read_text())

if __name__=='__main__':
    result=unittest.main(verbosity=2,exit=False).result
    (OUT/'verification.json').write_text(a.dump({'passed':result.wasSuccessful(),'tests':result.testsRun,'failures':len(result.failures),'errors':len(result.errors),'live_capture':False}))
    sys.exit(0 if result.wasSuccessful() else 1)
