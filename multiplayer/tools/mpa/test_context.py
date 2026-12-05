"""Focused MPA.2 verification; no debugger connection or physical experiment."""
import sys
sys.dont_write_bytecode=True
import asyncio, copy, hashlib, json, tempfile, unittest
from pathlib import Path
import context as ctx
from recorder import PROFILE, Recorder, verify_profile, ROOT
OUT=ROOT/'multiplayer/local/mpa2'
class ContextTests(unittest.TestCase):
    def context(self):return {'local':'024d48000001','source':'024d48000002','peers':['024d48000002'],'outer':'024d48000001'}
    def candidate(self):return {'context':self.context(),'session':{'epoch':1},'evidence':[{'path':'test','sha256':'0'*64}]}
    def test_resolution(self):
        a=self.candidate();self.assertEqual(ctx.resolve([])['state'],'unavailable')
        self.assertEqual(ctx.resolve([a,a])['state'],'recovered')
        b=copy.deepcopy(a);b['session']['epoch']=2;self.assertEqual(ctx.resolve([a,b])['state'],'ambiguous')
        b=copy.deepcopy(a);b['context']['local']='024d48000003';self.assertEqual(ctx.resolve([a,b])['state'],'ambiguous')
    def test_manifest_validation(self):
        r=dict(self.candidate(),corpus='test',record=0,packet_sha256='0'*64,state='recovered')
        manifest={'format':'mhnet-context-v1','records':[r]};ctx.validate_manifest(manifest)
        for edit in ['bad_version','duplicate','identity','source','evidence']:
            m=copy.deepcopy(manifest)
            if edit=='bad_version':m['format']='unknown'
            if edit=='duplicate':m['records']*=2
            if edit=='identity':m['records'][0]['context']['local']='ffffffffffff'
            if edit=='source':m['records'][0]['context']['source']='024d48000009'
            if edit=='evidence':m['records'][0]['evidence']=[]
            with self.assertRaises(ValueError):ctx.validate_manifest(m)
    def test_manifest_packet_binding(self):
        a=dict(self.candidate(),corpus='test',record=0,packet_sha256='0'*64,state='recovered')
        with self.assertRaises(ValueError):ctx.apply_manifest({'format':'mhnet-context-v1','records':[a]},'test',[{'data':b'not-matching'}],None)
    def test_recovery_and_reconciliation(self):
        report=json.loads((OUT/'replay.json').read_text());r=report['reconciliation']
        self.assertEqual(sum(r['captured_categories'].values()),r['captured_observations'])
        self.assertEqual(sum(r['context_states'].values()),r['captured_observations'])
        self.assertEqual(r['unique_captured_packets']+r['duplicate_captured_observations'],r['captured_observations'])
        self.assertEqual(r['synthetic_fixture_cases']+r['captured_observations']+r.get('executable_reference_cases',0),r['all_observations'])
        self.assertGreater(r['semantic_replay_attempts'],16)
        m=ctx.validate_manifest(json.loads((OUT/'contexts.json').read_text()))
        self.assertEqual(len(m['records']),r['captured_observations'])
        self.assertTrue(all(e['context'] is None for e in report['records'] if e['context_recovery']['state'] in ['ambiguous','unavailable']))
    def test_ip_reuse_is_not_global_mapping(self):
        m=json.loads((OUT/'contexts.json').read_text())
        r=[r for r in m['records'] if r['state']=='recovered' and 'pcap_frame' in r['session']]
        self.assertTrue(r);self.assertTrue(all(x['session']['epoch']>=1 for x in r))
        self.assertTrue(any(x['state']=='unavailable' and x['corpus'].endswith('decoded.json') for x in m['records']))
    def test_control_timeline_conflicts_and_gaps(self):
        import struct
        root=OUT/'test-inputs/pcap-context';folder=root/'archive/packet-captures';folder.mkdir(parents=True,exist_ok=True)
        data=bytes.fromhex('0000000102106003000000010000ffffffffffff0200ffff')
        local=bytes.fromhex('024d48000001');peer=bytes.fromhex('024d48000002');other=bytes.fromhex('024d48000003')
        for failure in ['conflict','gap']:
            frames=[]
            def frame(proto,src,dst,sp,dp,payload,seq=1):
                if proto==6:t=struct.pack('!HHII',sp,dp,seq,0)+bytes([0x50,0x10])+bytes(6)+payload
                else:t=struct.pack('!HHHH',sp,dp,8+len(payload),0)+payload
                ip=bytes([0x45,0])+struct.pack('!H',20+len(t))+bytes(5)+bytes([proto])+bytes(2)+bytes(src)+bytes(dst)
                frames.append(bytes(12)+b'\x08\x00'+ip+t)
            a=[10,0,0,1];b=[10,0,0,2]
            login=b'\x01'+local+bytes(128)+b'ULUS10391'+b'\x02MHP2Q023'
            connect=b'\x02'+bytes(128)+peer+bytes(b);ack=b'\x06'+peer
            frame(6,a,b,4000,27312,login)
            frame(6,b,a,27312,4000,connect+ack)
            frame(17,b,a,10000,10000,data)
            change=b'\x02'+bytes(128)+other+bytes(b)
            frame(6,b,a,27312,4000,change+ack,1+len(connect+ack)+(1 if failure=='gap' else 0))
            frame(17,b,a,10000,10000,data)
            raw=struct.pack('<IHHIIII',0xa1b2c3d4,2,4,0,0,65535,1)
            for f in frames:raw+=struct.pack('<IIII',1,0,len(f),len(f))+f
            pcap=folder/'mhfu-two-player.pcap';pcap.write_bytes(raw)
            corpus=root/'decoded.json';corpus.write_text(json.dumps({'packets':[{'n':n,'kind':'udp','sport':10000,'dport':10000,'src':'10.0.0.2','dst':'10.0.0.1','hex':data.hex()} for n in [3,5]]}))
            (root/'PROVENANCE.json').write_text(json.dumps({'inputs':{str(pcap):{'sha256':ctx.sha(pcap)}}}))
            recovered,issues=ctx.decoded_context(corpus,[{},{}],root)
            self.assertEqual(ctx.resolve(recovered[0])['state'],'recovered')
            if failure=='conflict':self.assertEqual(recovered[1]['state'],'ambiguous')
            else:self.assertEqual(ctx.resolve(recovered[1])['state'],'unavailable');self.assertTrue(issues)

    def test_us_profile(self):
        self.assertEqual(verify_profile(ROOT/'multiplayer/local/psp/EBOOT.ELF')['send_stub'],0x0890e550)
        d=OUT/'test-inputs';d.mkdir(exist_ok=True);p=d/'wrong.elf';p.write_bytes(b'not the US executable')
        with self.assertRaises(ValueError):verify_profile(p)
    def test_mocked_recorder(self):
        async def scenario():
            local=bytes.fromhex('024d48000001');peer=bytes.fromhex('024d48000002');data=bytes.fromhex('0000000102106003000000010000ffffffffffff0200ffff')
            memory={PROFILE['local_mac']:local,PROFILE['lobby_pointer']:(0x1000).to_bytes(4,'little'),0x1000+0xee3:b'\x02',0x1000+0x57c:local,0x1000+0x57c+200:peer,0x1000+0x12d5:b'\x02',0x2000:peer,0x3000:data,0x4000:len(data).to_bytes(4,'little'),0x5000:(10000).to_bytes(2,'little')}
            async def read(a,n):
                result=memory[a][:n]
                if len(result)!=n:raise ValueError('mock unreadable')
                return result
            rec=Recorder(PROFILE,max_packets=2,max_bytes=128,max_seconds=10)
            regs={'a0':1,'a1':0x2000,'a2':10000,'a3':0x3000,'t0':len(data),'t1':0,'t2':0,'ra':PROFILE['send_return'],'v0':0}
            await rec.hit(PROFILE['send_stub'],regs,1,read);await rec.hit(PROFILE['send_return'],regs,1,read)
            regs.update(a2=0x5000,t0=0x4000,ra=PROFILE['recv_return'])
            await rec.hit(PROFILE['recv_stub'],regs,1,read);await rec.hit(PROFILE['recv_return'],regs,1,read)
            out=rec.output();self.assertEqual([r['direction'] for r in out['records']],['send','receive'])
            self.assertEqual(out['bytes'],2*len(data));self.assertFalse(rec.active())
            self.assertTrue(all(r['context_state']=='unavailable' and r['game_roster']==[local.hex(),peer.hex()] for r in out['records']))
            (OUT/'mock-acquisition.json').write_text(json.dumps(out,sort_keys=True,indent=2)+'\n')
            return data,memory,regs,read
        asyncio.run(scenario())
    def test_acquisition_adapter(self):
        import run as mpa
        path=OUT/'test-inputs/acquisition.json'
        data=bytes.fromhex('0000000102106003000000010000ffffffffffff0200ffff')
        path.parent.mkdir(exist_ok=True)
        path.write_text(json.dumps({'format':'mhnet-acquisition-v1','profile':PROFILE,'records':[{'payload_hex':data.hex(),'sha256':hashlib.sha256(data).hexdigest(),'api_result':0,'port':10000,'direction':d,'local_mac':'024d48000001','peer_mac':'024d48000002'} for d in ['send','receive']]}))
        packets,issues=mpa.load_corpus(path)
        self.assertFalse(issues);self.assertEqual(len(packets),2)
        self.assertEqual([p['evidence']['api_direction'] for p in packets],['send','receive'])
        self.assertTrue(all(p['context'] is None for p in packets))

    def test_failed_or_oversize_call_not_recorded(self):
        async def scenario():
            async def read(a,n):return bytes.fromhex('024d48000001')[:n]
            rec=Recorder(PROFILE)
            regs={'a0':1,'a1':1,'a2':10000,'a3':1,'t0':9000,'t1':0,'t2':0,'ra':PROFILE['send_return'],'v0':0}
            await rec.hit(PROFILE['send_stub'],regs,1,read);self.assertFalse(rec.pending)
            self.assertFalse(rec.records);self.assertTrue(rec.events)
        asyncio.run(scenario())
if __name__=='__main__':unittest.main()
