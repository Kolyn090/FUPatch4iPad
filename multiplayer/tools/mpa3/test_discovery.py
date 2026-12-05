#!/usr/bin/env python3
"""Focused offline adapter/cache/report checks; no networking or production suites."""
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch
import discover as d


class DiscoveryTests(unittest.TestCase):
    def test_cache_hit_and_invalidation(self):
        with tempfile.TemporaryDirectory(dir=d.DEFAULT/'tmp') as tmp:
            p=Path(tmp)/'cache.json';calls=[]
            def make():calls.append(1);return {'value':len(calls)}
            self.assertEqual(d.cached(p,'a',make),{'value':1})
            before=p.read_bytes()
            self.assertEqual(d.cached(p,'a',make),{'value':1})
            self.assertEqual(p.read_bytes(),before)
            self.assertEqual(d.cached(p,'b',make),{'value':2})
            self.assertEqual(len(calls),2)

    def test_export_body_and_balanced_arguments(self):
        text='=== 088afe90 FUN_088afe90 ===\nBODY [[088afe90, 088aff00]]\nvoid FUN_088afe90(int a, int b)\n{\nfunc_0x088afe90(f(a,2),10);\n}\n'
        rows=list(d.sections(text));self.assertEqual(len(rows),1)
        self.assertEqual(rows[0][0],0x088afe90)
        self.assertEqual(d.arguments('f(a,2),10)',0),['f(a,2)','10'])

    def test_export_parser_excludes_signatures_and_nested_case_labels(self):
        with tempfile.TemporaryDirectory(dir=d.DEFAULT/'tmp') as tmp:
            root=Path(tmp);stage=root/'stage-fixture';stage.mkdir()
            (stage/'exports.txt').write_text('=== 088afe90 FUN_088afe90 ===\n'
                'void FUN_088afe90(int a, int b)\n{\nfunc_0x088afe90(f(a,2),10);\n}\n'
                '=== 0889d8a8 FUN_0889d8a8 ===\nvoid FUN_0889d8a8(int param_3)\n{\n'
                'switch(param_3) { case 0: switch(x) { case 99: break; } break; case 18: break; }\n}\n')
            out=root/'out';(out/'export-cache').mkdir(parents=True)
            with patch.object(d,'LOCAL',root):rows=d.cached_exports(out,d.mpa.Inputs(out))
            self.assertEqual(len(rows[0]['calls']),1)
            self.assertEqual(rows[0]['calls'][0]['constant_arguments'],[None,10])
            self.assertEqual(rows[1]['x_cases'],[0,18])

    def test_real_modkit_delay_slot_constant_and_overlay_identity(self):
        from mhfu.memory import Image
        load=0x09a5f300;selector=d.HELPERS['psp']['selector']
        # Selector is assigned in the JAL delay slot. The analyzer must see the callee's value.
        words=[0x27bdfff0,0xafbf000c,0x0c000000|((selector>>2)&0x03ffffff),0x2405000a,
               0x8fbf000c,0x03e00008,0x27bd0010,0]
        code=bytes(64)+struct.pack('<8I',*words)
        header=struct.pack('<4sIIIIIII',b'MWo3',7,load,len(code),0,0,0,0)+b'fixture.ovl'.ljust(32,b'\0')
        with tempfile.TemporaryDirectory(dir=d.DEFAULT/'tmp') as tmp:
            path=Path(tmp)/'fixture.bin';path.write_bytes(header+code)
            result=d.mips_index(path,Image(bytes(64),0x08804000),{selector})
            calls=[c for f in result['seed_neighborhood'] for c in f['calls'] if c['target']==d.HEX(selector)]
            self.assertEqual(len(calls),1);self.assertEqual(calls[0]['constant_arguments'][1],10)
            self.assertEqual(result['path'],str(path))

    def test_prepared_native_boundaries_override_overlapping_starts(self):
        inputs=d.mpa.Inputs(d.DEFAULT);bounds,corrections=d.native_bounds(inputs)
        correction=next(c for c in corrections if c['start']==0x1002293a0)
        self.assertEqual(bounds[correction['start']],correction['end'])
        self.assertNotIn(0x100229870,bounds)

    def test_binary_dispatch_tables_and_matrix_reconcile(self):
        matrix=json.loads(d.mpa.MATRIX.read_text());inputs=d.mpa.Inputs(d.DEFAULT)
        with tempfile.TemporaryDirectory(dir=d.DEFAULT/'tmp') as tmp:
            records=d.dispatch_tables(Path(tmp),inputs,matrix)
            self.assertEqual(len(records),76)
            self.assertEqual(len({r['id'] for r in records}),32)
            broken=[dict(r) for r in matrix];broken[0]['key']='0x6fff'
            with self.assertRaisesRegex(ValueError,'differs from seed row 0'):
                d.dispatch_tables(Path(tmp),inputs,broken)

    def test_reports_preserve_matrix_and_do_not_promote_candidates(self):
        atlas=json.loads((d.DEFAULT/'atlas.json').read_text());old=json.loads((d.LOCAL/'mpa2/atlas.json').read_text())
        self.assertEqual(atlas['lobby_rows'],old['lobby_rows'])
        discovery=atlas['automated_discovery'];counts=discovery['counts']
        self.assertEqual(counts['matrix_rows'],38)
        self.assertEqual(counts['discovered_unique_packet_ids'],len(discovery['packet_ids']))
        self.assertEqual(counts['candidate_observations'],len(discovery['candidates']))
        self.assertEqual(counts['discovered_x_subtype_values'],len(counts['x_subtype_values']))
        self.assertEqual(counts['dispatch_entries_revalidated'],76)
        self.assertTrue(all(c['confidence'] for c in discovery['candidates']))
        self.assertTrue(all(c['evidence'] for c in discovery['candidates']))

    def test_warm_command_reuses_analysis_and_is_byte_deterministic(self):
        names=['atlas.json','discovery.json','overlays.json','coverage.json','dispatch.json','psp-index.json','native-index.json','native-references.json','provenance.json','SUMMARY.md']
        before={n:(d.DEFAULT/n).read_bytes() for n in names}
        cache=list((d.DEFAULT/'mips-cache').glob('*.json'))+list((d.DEFAULT/'native-cache').glob('*.jsonl'))
        stamps={p:p.stat().st_mtime_ns for p in cache}
        original_run=d.subprocess.run
        def guarded(command,*args,**kwargs):
            if command[0]=='git':return original_run(command,*args,**kwargs)
            raise AssertionError('unexpected external analysis: '+str(command[0]))
        # Any extraction, ModKit re-analysis or headless invocation makes this fail immediately.
        with patch.object(d,'mips_index',side_effect=AssertionError('unexpected MIPS analysis')), \
             patch.object(d.subprocess,'run',side_effect=guarded), \
             patch.object(d.sys,'argv',['discover.py','all']):
            d.main()
        self.assertEqual(before,{n:(d.DEFAULT/n).read_bytes() for n in names})
        self.assertEqual(stamps,{p:p.stat().st_mtime_ns for p in cache})


if __name__=='__main__':
    program=unittest.main(verbosity=2,exit=False)
    result=program.result
    d.write(d.DEFAULT/'verification.json',{'format':'mhnet-mpa3-verification-v1','tests':result.testsRun,
        'failures':len(result.failures),'errors':len(result.errors),'passed':result.wasSuccessful(),
        'scope':'focused offline tooling; production supported-fixture results reused from MPA.2',
        'determinism':'warm full command requires byte-identical reports and forbids extraction, ModKit analysis and Ghidra execution'})
    sys.exit(0 if result.wasSuccessful() else 1)
