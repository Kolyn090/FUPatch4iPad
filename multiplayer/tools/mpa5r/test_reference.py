"""Focused offline reference generation, integrity and replay accounting tests."""
import copy,hashlib,importlib.util,json,subprocess,sys,unittest
from pathlib import Path
sys.dont_write_bytecode=True
spec=importlib.util.spec_from_file_location('reference_generator',Path(__file__).with_name('reference.py'))
g=importlib.util.module_from_spec(spec);spec.loader.exec_module(g)
sys.path.insert(0,str(g.ROOT/'multiplayer/tools/mpa'))
import reference as loader

class ReferenceTests(unittest.TestCase):
    def test_01_deterministic_execution_and_cache(self):
        path=g.generate(True); before=path.read_bytes()
        cases=json.loads(before)['records']; evidence={r['execution_evidence']:(path.parent/r['execution_evidence']).read_bytes() for r in cases}
        self.assertEqual(g.generate(True).read_bytes(),before)
        for name,raw in evidence.items():self.assertEqual((path.parent/name).read_bytes(),raw)
        stamp=path.stat().st_mtime_ns;g.generate();self.assertEqual(path.stat().st_mtime_ns,stamp)
    def test_02_calibration_and_capture_matches(self):
        p=json.loads((g.OUT/'reference-corpus.json').read_text())
        cal=json.loads(Path(p['preserved_calibration']['path']).read_text())
        self.assertEqual(cal['total_executions'],27)
        self.assertEqual(g.sha(p['preserved_calibration']['path']),p['preserved_calibration']['sha256'])
        self.assertEqual(p['counts']['controlled_cases'],14)
        captured=[r for r in p['records'] if r['input_origin']=='reconstructed_object_from_captured_wire']
        self.assertTrue(captured);self.assertLessEqual(len(captured),8)
        self.assertTrue(all(r['capture_evidence'] and r['replay_envelope'] is None for r in captured))
        self.assertGreaterEqual(sum(r['existing_golden_match'] for r in p['records']),3)
        self.assertTrue(all(r['repeated_executions']==2 for r in p['records']))
    def test_03_integrity_and_separation(self):
        path=g.OUT/'reference-corpus.json';packets,p=loader.load(path)
        self.assertEqual(len(packets),13)
        self.assertTrue(all(r['context_recovery']['state']=='executable_reference_fixture' for r in packets))
        bad=copy.deepcopy(p);bad['records'][0]['output_hex']='ff'+bad['records'][0]['output_hex'][2:]
        q=g.OUT/'invalid-reference.json'
        try:
            q.write_text(json.dumps(bad))
            with self.assertRaises(ValueError):loader.load(q)
            bad=copy.deepcopy(p);bad['provenance'][0]['sha256']='0'*64;q.write_text(json.dumps(bad))
            with self.assertRaises(ValueError):loader.load(q)
        finally:q.unlink(missing_ok=True)
    def test_04_runtime_failure_rejected(self):
        r=json.loads((g.OUT/'reference-corpus.json').read_text())['records'][0]
        d=json.loads((g.OUT/r['execution_evidence']).read_text());d['dispatch_misses']=1
        with self.assertRaises(ValueError):g.check_execution(d,bytes.fromhex(r['input_hex']),bytes.fromhex(r['output_hex']),r['cursor'])
    def test_05_replay_accounting(self):
        subprocess.run([sys.executable,str(g.ROOT/'multiplayer/tools/mpa/run.py'),'--reference-corpus',str(g.OUT/'reference-corpus.json')],check=True,stdout=subprocess.DEVNULL)
        report=json.loads((g.ROOT/'multiplayer/local/mpa2/replay.json').read_text());r=report['reconciliation']
        self.assertEqual(r['all_observations'],r['captured_observations']+r['synthetic_fixture_cases']+r['executable_reference_cases'])
        self.assertEqual(sum(r['executable_reference_categories'].values()),13)
        self.assertEqual(r['synthetic_fixture_cases'],16)
        refs=[e for e in report['records'] if 'reference_case' in e['evidence']]
        self.assertEqual(len(refs),13)
        categories={e['evidence']['reference_case']:e['category'] for e in refs}
        for name in ['posted','joined','cancelled_residue','hall']:self.assertEqual(categories['minidata.'+name],'verified_translation')
        self.assertEqual(categories['descriptor.nine_units'],'malformed')
        self.assertEqual(categories['identity.peer3'],'malformed')
    def test_06_cached_dependency_scope(self):
        p=json.loads((g.OUT/'dependencies.json').read_text());d={r['address']:r for r in p['candidates']}
        self.assertEqual(d['0x088B63A4']['cached_direct_closure_count'],9)
        self.assertEqual(d['0x0889D8A8']['missing_resident_ranges'],['0x09C279F0'])
        self.assertTrue(all(r['execution']=='DEFERRED' for r in p['candidates']))
if __name__=='__main__':unittest.main()
