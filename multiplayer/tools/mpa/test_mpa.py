"""Focused offline MPA tests; invoked after the ordinary atlas command."""
import importlib.util, json, hashlib, subprocess, sys, unittest
from pathlib import Path
sys.dont_write_bytecode=True
spec=importlib.util.spec_from_file_location('mpa',Path(__file__).with_name('run.py'))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
OUT=m.LOCAL/'mpa2'
class MpaTests(unittest.TestCase):
    def test_matrix_coverage(self):
        atlas=json.loads((OUT/'atlas.json').read_text())
        matrix=json.loads(m.MATRIX.read_text())
        self.assertEqual([r['legacy_matrix'] for r in atlas['lobby_rows']],matrix)
        self.assertEqual(len(atlas['lobby_rows']),38)
        for r in atlas['lobby_rows']:self.assertTrue(r['evidence'])
    def test_categories(self):
        for status,policy,eligible,want in [('ok','ok',True,'verified_translation'),('unsupported_schema','ok',True,'unsupported'),('malformed_record','ok',True,'malformed'),('missing_membership','ok',True,'context_rejection'),('ok','invalid_mac',True,'policy_rejection'),('ok','ok',False,'policy_rejection')]:
            self.assertEqual(m.classify(status,policy,eligible),want)
    def test_real_codec_failures(self):
        provenance=json.loads((OUT/'provenance.json').read_text());exe=OUT/'build'/provenance['toolchain']['source_fingerprint']/'replay'
        # Existing known header-only fixture, independently serialized as both ABIs.
        def wire(key,body=b''):
            return bytes.fromhex('000000010210')+key.to_bytes(2,'big')+len(body).to_bytes(2,'big')+bytes.fromhex('00010000ffffffffffff0200ffff')+body
        records=[wire(0x6003),wire(0x7777),wire(0x6003,b'\x01'),wire(0x6003)[:-1]]
        req=''.join('psp_to_native 024d48000001 024d48000002 024d48000002 ffffffffffff '+p.hex()+'\n' for p in records)
        lines=subprocess.check_output([str(exe)],input=req,text=True).splitlines()
        self.assertEqual([int(l.split()[0]) for l in lines],[0,21,20,23])
        denied=subprocess.check_output([str(exe)],input='psp_to_native 024d48000001 024d48000009 024d48000002 ffffffffffff '+records[0].hex()+'\n',text=True).split()
        self.assertEqual(int(denied[0]),22)  # Actual missing-membership outcome.
        # A valid default-codec 6708 record remains outside outbound eligibility.
        native=bytes.fromhex('0000000101106708000000010000')+b'XXXXXXXXXXXX\0\0\0\0'+bytes.fromhex('0200ffff')
        line=subprocess.check_output([str(exe)],input='native_to_psp 024d48000001 024d48000002 024d48000002 ffffffffffff '+native.hex()+'\n',text=True).split()
        self.assertEqual(int(line[0]),0);self.assertEqual(line[4],'0')
    def test_fixture_goldens(self):
        r=json.loads((OUT/'replay.json').read_text());fixtures=[p for p in r['records'] if 'fixture' in p['evidence']]
        self.assertEqual(len(fixtures),16)
        self.assertTrue(all(p['golden_match'] and p['category']=='verified_translation' for p in fixtures))
    def test_partial_capture_and_integrity(self):
        temp=OUT/'test-inputs';temp.mkdir(exist_ok=True)
        p=temp/'mhnet-lobby-partial.cap';p.write_bytes(b'123')
        packets,issues=m.load_corpus(p);self.assertFalse(packets);self.assertEqual(issues[0]['error'],'invalid_capture_header')
        p=temp/'corpus.json';p.write_text(json.dumps({'format':'mhnet-pdp-corpus-v1','packets':[{'metadata':{'raw_hex':'00','raw_complete':'1','os_truncated':'0','datagram_length':'1'},'sha256':'bad'}]}))
        self.assertEqual(m.load_corpus(p)[1][0]['error'],'packet_hash_mismatch')
    def test_deterministic_cached_run(self):
        names=['atlas.json','replay.json','provenance.json','SUMMARY.md']
        before={n:hashlib.sha256((OUT/n).read_bytes()).hexdigest() for n in names}
        binaries={str(p):p.stat().st_mtime_ns for p in (OUT/'build').glob('*/replay')}
        args=[sys.executable,str(Path(__file__).with_name('run.py'))]
        references=json.loads((OUT/'replay.json').read_text()).get('executable_references')
        if references:args+=['--reference-corpus',references['manifest']]
        subprocess.run(args,check=True,stdout=subprocess.DEVNULL)
        self.assertEqual(before,{n:hashlib.sha256((OUT/n).read_bytes()).hexdigest() for n in names})
        self.assertEqual(binaries,{str(p):p.stat().st_mtime_ns for p in (OUT/'build').glob('*/replay')})
if __name__=='__main__':unittest.main()
