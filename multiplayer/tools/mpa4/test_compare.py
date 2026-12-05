#!/usr/bin/env python3
"""Focused MPA.4 verification; no extraction, instruction analysis or production tests."""
import contextlib
import copy
import io
import hashlib
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch
import compare as c
import ir
import normalize as norm


def record(body,platform='psp',evidence=None):
    return {'body':body,'entry':hex(norm.PAIRS['u8'][0 if platform=='psp' else 1]),'platform':platform,
            'evidence':evidence or {'path':str(Path(__file__).resolve()),'line':1},
            'module_provenance':'synthetic test fixture','boundary_conflict':False}


def fixture(body,**kwargs):
    r=record(body,**kwargs)
    return norm.Normalizer({}).fragment(r,body,builder=True)


def summary(ops,**kwargs):return dict(operations=ops,unresolved=[],complete=True,**kwargs)


def scalar(width=2,order='big',value=('arg',1),offset=0):
    return {'kind':'scalar_write','space':'wire','offset':offset,'width':width,'value':value,'byte_order':order,'evidence':[]}


class CompareTests(unittest.TestCase):
    def test_four_exact_reference_probes(self):
        saved=json.loads((c.DEFAULT/'validation.json').read_text())
        self.assertTrue(saved['passed']);self.assertEqual(len(saved['reference_cases']),4)
        for r in saved['reference_cases']:self.assertTrue(r['passed'] and r['exact_operand_probe_passed'])

    def test_equal_total_size_does_not_establish_equivalence(self):
        p=summary([scalar(2,offset=0),scalar(2,offset=2)])
        n=summary([scalar(4,offset=0)])
        result=c.compare(p,n)
        self.assertNotIn('structurally_equivalent',result['classifications'])
        self.assertIn('field_width_difference',result['classifications'])
        self.assertIn('unresolved',c.compare(summary([]),summary([]))['classifications'])

    def test_byte_order_unknown_value_and_narrowing(self):
        self.assertIn('unresolved',c.compare(summary([scalar()]),summary([scalar(order='little')]))['classifications'])
        for statement in ['func_0x088affe8(param_1,unaff_a1);','uVar1 = func_0x088affe8(param_1,unaff_a1);']:
            s=fixture('void f(short *param_1) { undefined4 uVar1; '+statement+' }')
            self.assertFalse(s['complete']);self.assertIn('unresolved',c.compare(s,s)['classifications'])
        state=ir.State();self.assertEqual(state.expr('1 < 2'),ir.n(1))
        with self.assertRaises(ir.Unknown):state.expr('1 / 0')

    def test_unknown_widths_and_numeric_conversions_remain_unresolved(self):
        for body in ['void f(short *param_1,int param_2) { func_0x088affe8(param_1,*param_2); }',
                     'void f(short *param_1,float param_2) { func_0x088affe8(param_1,(int)param_2); }',
                     'void f(short *param_1,bool param_2) { func_0x088affe8(param_1,param_2); }',
                     'void f(short *param_1,char **param_2) { func_0x088affe8(param_1,*param_2); }']:
            s=fixture(body);self.assertFalse(s['complete'],body)
            self.assertIn('unresolved',c.compare(s,s)['classifications'])

    def test_conditional_cursor_and_memory_fill_are_conservative(self):
        s=fixture('void f(short *param_1,int param_2) { if(param_2) { func_0x088affe8(param_1,1); } func_0x088affe8(param_1,2); }')
        writes=[o for o in s['operations'] if o['kind']=='scalar_write']
        self.assertTrue(writes);self.assertTrue(all(not isinstance(o['offset'],int) for o in writes))
        self.assertIn('unresolved',c.compare(s,s)['classifications'])
        f=fixture('void f(short *param_1) { _memset(param_1,0,16); }')
        self.assertFalse(f['complete']);self.assertTrue(any(o['kind']=='memory_fill' for o in f['operations']))
        a=dict(scalar(1,offset=0),conditions=['if(a)']);b=dict(scalar(1,offset=1),conditions=[])
        self.assertEqual(len(ir.coalesce([a,b])),2)

    def test_concat_preserves_only_the_same_destination_subpiece(self):
        def run(source):
            body='void f(int param_1) { undefined8 uStack_10; undefined8 uStack_20; uStack_10 = CONCAT44('+source+'._4_4_,param_1); }'
            return norm.Normalizer({}).fragment(record(body),body,stack_origin=-16)
        own=run('uStack_10');other=run('uStack_20')
        self.assertEqual([o['offset'] for o in own['operations']],[0])
        self.assertEqual([o['offset'] for o in other['operations']],[0,4])

    def test_nested_argument_scopes_are_not_silently_equal(self):
        nested={'kind':'nested_serializer_call','role':'D','arguments':[('arg',0),('arg',1)],'operations':[scalar()],'evidence':[]}
        different=copy.deepcopy(nested);different['arguments'][1]=('arg',2)
        self.assertIn('unresolved',c.compare(summary([nested]),summary([different]))['classifications'])

    def test_text_and_jsonl_source_locations(self):
        r=json.loads((c.DEFAULT/'comparisons.json').read_text())
        for reference in r['validation']:
            for side in ['psp','native']:
                for op in reference[side+'_operations']:
                    for e in op['evidence']:
                        line=Path(e['path']).read_text().splitlines()[e['line']-1]
                        self.assertIn(e['text'].splitlines()[0].strip(),line)
        body='void f(short *param_1,int param_2) {\n func_0x088affe8(param_1,param_2);\n}'
        s=fixture(body,evidence={'path':'fixture.jsonl','line':7,'format':'jsonl'})
        e=s['operations'][0]['evidence'][0]
        self.assertEqual(e['line'],7);self.assertEqual(e['c_line'],2)

    def test_reports_reconcile_and_preserve_verified_atlas(self):
        report=json.loads((c.DEFAULT/'comparisons.json').read_text());counts=json.loads((c.DEFAULT/'coverage.json').read_text())
        self.assertEqual(counts['normalized_functions'],166);self.assertEqual(counts['comparisons'],108)
        self.assertEqual(len(report['pairs'])+len(report['x_subtypes']),counts['comparisons'])
        self.assertEqual(sum(counts['confidence'].values()),counts['comparisons'])
        a=json.loads((c.DEFAULT/'atlas.json').read_text());old=json.loads((c.LOCAL/'mpa3/atlas.json').read_text())
        self.assertEqual(a['lobby_rows'],old['lobby_rows']);self.assertTrue(a['cross_isa_serialization']['production_support_unchanged'])

    def test_warm_determinism_without_normalization_or_external_analysis(self):
        names=['normalized.json','comparisons.json','validation.json','atlas.json','coverage.json','provenance.json','SUMMARY.md','UNRESOLVED.md','unresolved.json']
        before={n:(c.DEFAULT/n).read_bytes() for n in names}
        caches=list((c.DEFAULT/'cache').glob('*.json'));stamps={p:p.stat().st_mtime_ns for p in caches}
        with patch.object(norm.Normalizer,'fragment',side_effect=AssertionError('unexpected normalization')), \
             patch.object(c.m3.subprocess,'run',side_effect=AssertionError('unexpected external command')), \
             patch.object(sys,'argv',['compare.py']),contextlib.redirect_stdout(io.StringIO()):c.main()
        for name in names:self.assertEqual(hashlib.sha256(before[name]).hexdigest(),hashlib.sha256((c.DEFAULT/name).read_bytes()).hexdigest(),name)
        self.assertEqual(stamps,{p:p.stat().st_mtime_ns for p in caches})


if __name__=='__main__':
    result=unittest.main(verbosity=2,exit=False).result
    c.m3.write(c.DEFAULT/'verification.json',{'format':'mhnet-mpa4-verification-v1','tests':result.testsRun,
        'failures':len(result.failures),'errors':len(result.errors),'passed':result.wasSuccessful(),
        'scope':'MPA.4 only; calibration, conservative handling, evidence, atlas preservation and warm cache determinism'})
    sys.exit(0 if result.wasSuccessful() else 1)
