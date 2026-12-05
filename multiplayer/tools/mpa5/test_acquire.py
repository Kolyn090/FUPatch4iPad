#!/usr/bin/env python3
"""Offline MPA.5 tests. FakeClient is an API stub, not a debugger implementation."""
import asyncio
import os
import contextlib
import copy
import json
from pathlib import Path
from types import SimpleNamespace as NS
import struct
import sys
import unittest
from unittest.mock import patch
import acquire as a

OUT=Path(os.environ.get('MPA5_TEST_OUTPUT',a.LOCAL/'mpa5/verification')).resolve();OUT.mkdir(parents=True,exist_ok=True);(OUT/'.mpa-output').touch()
ELF=a.LOCAL/'psp/EBOOT.ELF'


class FakeClient:
    def __init__(self,events=(),version='fixture',wrong_code=False,fail_at=None,paused=False):
        self.image=a.Eboot.from_path(ELF);self.events=list(events);self.version=version;self.wrong_code=wrong_code
        self.fail_at=fail_at;self.stepping=paused;self.pc=0;self.points={};self.trace_points={};self.resumes=0;self.armed=0;self.memory={};self.regs={}
        self.put(a.old.PROFILE['local_mac'],bytes.fromhex('024d48000001'))
        self.put(a.old.PROFILE['lobby_pointer'],(0x09010000).to_bytes(4,'little'))
        self.put(0x09010000+0xee3,b'\x02');self.put(0x09010000+0x12d5,b'\x03')
        self.put(0x09010000+0x57c,bytes.fromhex('024d48000001')+bytes(194))
        self.put(0x09010000+0x57c+200,bytes.fromhex('024d48000002')+bytes(194))
    def put(self,address,value):self.memory.update({address+i:b for i,b in enumerate(value)})
    async def read(self,address,size):
        if self.fail_at is not None and address==self.fail_at:raise ValueError('injected memory failure')
        try:data=bytearray(self.image.read(address,size))
        except Exception:data=bytearray(size)
        for i in range(size):
            if address+i in self.memory:data[i]=self.memory[address+i]
        if self.wrong_code and address==self.image.text.start:data[0]^=1
        return bytes(data)
    async def game(self):
        from ppsspp_debug import GameInfo
        return GameInfo('ULUS10391',self.version,'mock game')
    async def status(self):return NS(stepping=self.stepping,pc=self.pc)
    async def breakpoints(self):return []
    async def watchpoints(self):return []
    async def threads(self):return [NS(id=1,current=True)]
    async def registers(self,thread):return self.regs.copy()
    @contextlib.asynccontextmanager
    async def paused(self):
        before=self.stepping;self.stepping=True
        try:yield
        finally:
            if not before:await self.resume()
    @contextlib.asynccontextmanager
    async def breakpoint(self,address,**kwargs):
        self.armed+=1;q=asyncio.Queue();self.points[address]=q
        async def stream():
            while True:yield await q.get()
        try:yield stream()
        finally:self.points.pop(address,None)
    @contextlib.asynccontextmanager
    async def trace(self,addresses,**kwargs):
        q=asyncio.Queue()
        for address in addresses:self.trace_points[address]=q
        async def stream():
            while True:yield await q.get()
        try:yield stream()
        finally:self.trace_points.clear()
    async def resume(self):
        self.stepping=False;self.resumes+=1
        while self.events:
            pc,regs,updates=self.events.pop(0)
            for address,value in updates:self.put(address,value)
            if pc in self.trace_points:
                await self.trace_points[pc].put(NS(pc=pc,address=pc,stopped=False,message='trace'));continue
            if pc not in self.points:continue
            self.regs=regs;self.stepping=True;self.pc=pc
            await self.points[pc].put(NS(pc=pc,address=pc,stopped=True));break


def scenario(recipe='hall-entry-presence'):
    p=a.plan(recipe,ELF,'fixture');p['limits'].update(hits=4,samples=4)
    f=FakeClient();source=0x09001000;builder=0x09002000;peer=0x09003000;payload=0x09004000
    f.put(source,bytes(160)+(160).to_bytes(2,'little')+bytes(2));f.put(builder,bytes(4))
    f.put(peer,bytes.fromhex('024d48000002'))
    data=bytes.fromhex('0000000102106003000000010000ffffffffffff0200ffff');f.put(payload,data)
    regs={'a0':builder,'a1':source,'a2':0,'a3':0,'t0':0,'t1':0,'t2':0,'ra':0x088b15e4,'sp':0x09ff0000,'v0':0}
    send=dict(regs,a0=1,a1=peer,a2=10000,a3=payload,t0=len(data),ra=a.old.PROFILE['send_return'])
    f.events=[(a.TARGETS['B']['address'],regs,[]),
              (regs['ra'],regs,[(builder,b'\xa2\x00\xa2\x00'),(builder+24,b'\x00\xa0'+bytes(160))]),
              (a.old.PROFILE['send_stub'],send,[]),(a.old.PROFILE['send_return'],send,[])]
    return p,f


class AcquisitionTests(unittest.TestCase):
    def test_mock_capture_is_deterministic_and_replay_compatible(self):
        async def run():
            p,f=scenario();r=await a.drive(f,p,ELF,p['limits'],clock=lambda:0,run_id='mock')
            self.assertFalse(f.points);self.assertFalse(f.trace_points);self.assertFalse(f.stepping)
            self.assertEqual(r['status'],'bounded_capture');self.assertEqual(len(r['serializers']),1)
            self.assertEqual(r['serializers'][0]['output']['hex'],'00a0'+'00'*160)
            self.assertEqual(len(r['acquisition']['records']),1)
            self.assertIsNone(r['acquisition']['records'][0]['session']['transport_epoch'])
            self.assertEqual(r['acquisition']['records'][0]['runtime_context']['status'],3)
            return r
        one=asyncio.run(run());two=asyncio.run(run());self.assertEqual(a.dump(one),a.dump(two))
        out=OUT/'mock-session';out.mkdir(exist_ok=True)
        for name in ['acquisition.json','serializers.json','trace.json','plan.json','contexts.json','manifest.json']:
            if (out/name).exists():(out/name).unlink()
        a.save(out,one);packets,issues=a.mpa.load_corpus(out/'acquisition.json')
        self.assertEqual(len(packets),1);self.assertFalse(issues);self.assertIsNone(packets[0]['context'])
        a.contexts.validate_manifest(json.loads((out/'contexts.json').read_text()))
        with self.assertRaises(FileExistsError):a.save(out,one)

    def test_wrong_game_version_and_code_fail_before_arming(self):
        for version,bad in [('wrong',False),('fixture',True)]:
            p,f=scenario();f.version=version;f.wrong_code=bad
            r=asyncio.run(a.drive(f,p,ELF,p['limits'],clock=lambda:0,run_id='mock'))
            self.assertEqual(f.armed,0);self.assertEqual(r['status'],'incomplete');self.assertFalse(f.points)

    def test_prepaused_cpu_is_not_resumed(self):
        p,f=scenario();f.stepping=True
        r=asyncio.run(a.drive(f,p,ELF,p['limits'],clock=lambda:0))
        self.assertEqual(f.resumes,0);self.assertTrue(f.stepping);self.assertEqual(f.armed,0)

    def test_read_failure_and_return_mismatch_cleanup(self):
        for mode in ['read','stack']:
            p,f=scenario()
            if mode=='read':f.fail_at=0x09001000
            else:
                pc,regs,updates=f.events[1];f.events[1]=(pc,dict(regs,sp=0x09ff0004),updates)
            r=asyncio.run(a.drive(f,p,ELF,p['limits'],clock=lambda:0))
            self.assertEqual(r['status'],'incomplete');self.assertFalse(f.points);self.assertFalse(f.stepping)
            if mode=='stack':self.assertEqual(len(r['pending_serializers']),1)

    def test_cancel_preserves_partial_manifest_and_removes_instrumentation(self):
        async def run():
            p,f=scenario();f.events=[]
            task=asyncio.create_task(a.drive(f,p,ELF,p['limits'],clock=lambda:0,run_id='cancelled'))
            while not f.armed:await asyncio.sleep(0)
            await asyncio.sleep(0);task.cancel();result=await task
            self.assertEqual(result['status'],'incomplete');self.assertIn('cancelled',result['stop_reason'])
            self.assertFalse(f.points);self.assertFalse(f.stepping)
        asyncio.run(run())

    def test_memory_and_deadline_budgets(self):
        async def run():
            async def read(a,n):return bytes(n)
            b=a.BoundedRead(read,8,10,lambda:0)
            with self.assertRaises(ValueError):await b(1,1)
            await b(0x09000000,8)
            with self.assertRaises(ValueError):await b(0x09000000,1)
            with self.assertRaises(TimeoutError):await a.BoundedRead(read,10,0,lambda:1)(0x09000000,1)
        asyncio.run(run())

    def test_runtime_overlay_identity_and_unknown_address(self):
        async def run():
            resolver=a.Resolver(ELF);f=FakeClient();r=resolver.inventory[0]
            raw=Path(r['binary']['path']).read_bytes();load=int(r['load'],16);f.put(load,raw)
            value=await resolver.resolve(int(r['text_start'],16)+64,f.read)
            self.assertEqual(value['module']['sha256'],r['binary']['sha256'])
            f.put(load+80,b'\xff')
            with self.assertRaises(ValueError):await resolver.resolve(int(r['text_start'],16)+64,f.read)
            with self.assertRaises(ValueError):await resolver.resolve(0x09000000,f.read)
        asyncio.run(run())

    def test_modkit_trace_scope_and_profile_audit(self):
        p,f=scenario('quest-details');p['targets']={'B':dict(a.TARGETS['B'],evidence={})}
        f.events.insert(0,(p['trace_addresses'][0],{},[]))
        r=asyncio.run(a.drive(f,p,ELF,p['limits'],clock=lambda:0))
        self.assertEqual(len(r['trace']),1);self.assertFalse(r['trace'][0]['atomic_snapshot']);self.assertFalse(f.trace_points)
        audit=a.audit();self.assertIn('ULES01213',audit['profiles']);self.assertIn('not verified',audit['profiles']['ULUS10391']['navigation'])

    def test_extended_deadline_and_original_defaults(self):
        p=a.plan('quest-dissolution',ELF,'1.01');p['limits'].update(seconds=180,rolling=True)
        now=[0];c=a.Capture(p,p['limits'],clock=lambda:now[0]);now[0]=120
        self.assertTrue(c.active());now[0]=180;self.assertFalse(c.active())
        base=a.plan('hall-entry-presence',ELF)
        self.assertEqual((base['limits']['seconds'],base['limits']['hits'],base['limits']['samples']),(30,256,64))

    def test_rolling_capture_retains_event_and_trigger_cleans_up(self):
        p,f=scenario('quest-dissolution');original=list(f.events)
        p['limits'].update(seconds=180,hits=128,samples=1,packets=2,payload_bytes=4096,rolling=True,stop_pc=0x0889a88c)
        # Repeat the same bounded appender/API scenario; reset writer at each entry.
        events=[]
        for _ in range(5):
            for i,(pc,regs,updates) in enumerate(original):
                events.extend((p['trace_addresses'][0],{},[]) for _ in range(4))
                events.append((pc,regs,[(0x09002000,bytes(4))] if i==0 else updates))
        regs=dict(original[0][1],s0=0x09010000,a0=0x8007,v1=0x8003)
        events.append((0x0889a88c,regs,[]));f.events=events
        r=asyncio.run(a.drive(f,p,ELF,p['limits'],clock=lambda:0,run_id='rolling'))
        self.assertEqual(r['stop_reason'],'explicit_event_trigger')
        self.assertEqual(len(r['trace']),64);self.assertEqual(r['traces_evicted'],16)
        self.assertEqual(len(r['serializers']),1);self.assertEqual(r['samples_evicted'],4)
        self.assertEqual(len(r['acquisition']['records']),2)
        self.assertEqual(r['acquisition']['observed_packets'],5);self.assertEqual(r['acquisition']['evicted_packets'],3)
        e=next(e for e in r['events'] if e.get('event')=='room_result')
        self.assertEqual(e['branch_operands']['a0'],0x8007);self.assertEqual(len(e['result_state_hex']),24)
        self.assertEqual(len(e['stack_hex']),128)
        self.assertFalse(f.points);self.assertFalse(f.trace_points);self.assertFalse(f.stepping)

    def test_hit_exhaustion_and_event_read_failure_cleanup(self):
        p,f=scenario();p['limits'].update(hits=1)
        r=asyncio.run(a.drive(f,p,ELF,p['limits'],clock=lambda:0))
        self.assertEqual(r['hits'],1);self.assertEqual(r['status'],'incomplete')
        self.assertFalse(f.points);self.assertFalse(f.stepping)
        p,f=scenario('quest-dissolution');p['limits'].update(hits=16,rolling=True)
        f.events=[(0x0889a88c,dict(f.events[0][1],s0=0x09010000),[])];f.fail_at=0x09010000+0x1af4
        r=asyncio.run(a.drive(f,p,ELF,p['limits'],clock=lambda:0))
        self.assertEqual(r['status'],'incomplete');self.assertIn('injected',r['stop_reason'])
        self.assertFalse(f.points);self.assertFalse(f.stepping)

    def test_extended_cli_is_offline_and_requires_resume_approval(self):
        import tempfile,io
        with tempfile.TemporaryDirectory(dir=OUT) as tmp:
            dest=Path(tmp)/'plan'
            args=['acquire.py','--recipe','quest-dissolution','--port','54622','--game-version','1.01','--seconds','180','--hits','16384','--samples','256','--rolling','--output',str(dest)]
            with patch.object(a.AsyncClient,'connect',side_effect=AssertionError('no connection')),patch.object(sys,'argv',args),contextlib.redirect_stdout(io.StringIO()):a.main()
            p=json.loads((dest/'plan.json').read_text())
            self.assertEqual(p['endpoint']['port'],54622);self.assertEqual(p['limits']['seconds'],180)
            for extra in [['--live'],['--seconds','181'],['--samples','2049']]:
                argv=args[:-1]+[str(Path(tmp)/'rejected')]+extra
                with patch.object(a.AsyncClient,'connect',side_effect=AssertionError('no connection')),patch.object(sys,'argv',argv),contextlib.redirect_stderr(io.StringIO()):
                    with self.assertRaises(SystemExit):a.main()

    def test_resident_site_jit_requires_exact_original_and_rejects_patch(self):
        async def run():
            f=FakeClient();resolver=a.Resolver(ELF);addr=0x088b0284
            expected=resolver.resident.read(addr,16)
            async def disasm(address,count):
                return {'lines':[{'type':'opcode','address':address+i*4,'addressSize':4,'encoding':int.from_bytes(expected[i*4:i*4+4],'little')} for i in range(count)]}
            resolver.disasm=disasm
            f.put(addr,bytes.fromhex('01000068'))
            check=await resolver.check_resident(addr,f.read)
            self.assertFalse(check['raw_match']);self.assertEqual(check['original_verification']['substitution_words'],1)
            await resolver.resolve(addr,f.read)
            f.put(addr,bytes.fromhex('feffff68'));await resolver.check_resident(addr,f.read)
            f.put(addr,bytes.fromhex('00000000'))
            with self.assertRaises(ValueError):await resolver.check_resident(addr,f.read)
            f.put(addr,bytes.fromhex('01000068'))
            async def wrong(address,count):return {'lines':[]}
            resolver.disasm=wrong
            with self.assertRaises(ValueError):await resolver.check_resident(addr,f.read)
        asyncio.run(run())

    def test_plan_never_connects_and_lane_is_isolated(self):
        from ppsspp_debug import Lane
        lane=Lane(7,a.LOCAL/'mpa5/lanes');self.assertEqual(lane.port,45107)
        self.assertTrue(lane.home.is_relative_to(a.LOCAL));self.assertTrue(lane.stick.is_relative_to(lane.home))
        with patch.object(a.AsyncClient,'connect',side_effect=AssertionError('must not connect')):
            for name in a.RECIPES:
                p=a.plan(name,ELF);self.assertFalse(p['navigation']['automatic_departure']);self.assertTrue(p['references'])


if __name__=='__main__':
    result=unittest.main(verbosity=2,exit=False).result
    (OUT/'verification.json').write_text(a.dump({'format':'mhnet-mpa5-verification-v1','passed':result.wasSuccessful(),
        'tests':result.testsRun,'failures':len(result.failures),'errors':len(result.errors),'live_experiment':False}))
    sys.exit(0 if result.wasSuccessful() else 1)
