#!/usr/bin/env python3
"""Deterministic, offline cross-ISA comparison of cached serialization operations."""
import argparse
import collections
import copy
import itertools
import json
from pathlib import Path
import re
import sys
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'mpa3'))
import discover as m3
import ir
import normalize as norm

ROOT,LOCAL=m3.ROOT,m3.LOCAL
DEFAULT=LOCAL/'mpa4'
VERSION=1


def jsonable(value):return json.loads(m3.mpa.dump(value))


def catalog(inputs):
    index=json.loads((LOCAL/'mpa3/exports.json').read_text());files={};texts={}
    result={};rejected=[]
    corrections=json.loads((LOCAL/'mpa3/native-index.json').read_text())['prepared_function_corrections']
    for row in index:
        path=Path(row['evidence']['path'])
        if path not in files:
            texts[path]=path.read_text(errors='replace')
            files[path]=[(a,b,line) for a,b,line in m3.sections(texts[path])];inputs.hash(path)
        for address,body,line in files[path]:
            if address!=int(row['entry'],16) or line!=row['evidence']['line']:continue
            platform=row['platform'];key=(platform,hex(address))
            conflict=platform=='native' and any(c['start']<address<=c['end'] for c in corrections)
            rank=(not conflict,'stage4d1/' in str(path),'stage3d/' in str(path),
                  'unaff_' not in body,'Bad instruction' not in body,len(body),str(path))
            header_offset=sum(len(s) for s in texts[path].splitlines(keepends=True)[:line-1])
            body_line=texts[path][:texts[path].find(body,header_offset)].count('\n')+1
            record={'platform':platform,'entry':hex(address),'body':body,
                    'evidence':{'path':str(path),'line':line,'body_line':body_line,'sha256':inputs.hash(path)['sha256']},
                    'module_provenance':'native profiled executable' if platform=='native' else 'resident ULUS10391 EBOOT' if address<0x09a00000 else 'historical overlay export: module hash unbound',
                    'boundary_conflict':conflict,'warnings':sorted(set(re.findall(r'/\*\s*(WARNING:.*?)\*/',body,re.S)))}
            if key not in result or rank>result[key][0]:result[key]=(rank,record)
    native=json.loads((LOCAL/'mpa3/native-index.json').read_text());source=Path(native['cache']);inputs.hash(source)
    for line,r in enumerate(native['records'],1):
        if 'c' not in r:continue
        key=('native',r['entry'])
        if key not in result:
            result[key]=((True,False,False,True,True,len(r['c']),str(source)),
                         {'platform':'native','entry':r['entry'],'body':r['c'],'evidence':{'path':str(source),'line':line,'format':'jsonl','sha256':inputs.hash(source)['sha256']},
                          'module_provenance':'MPA.3 native project/executable hashes','boundary_conflict':False,'warnings':['Ghidra warning'] if 'WARNING' in r['c'] else []})
    return {k:v for k,(_,v) in result.items()}


def canonical(op):
    if isinstance(op,dict):return {k:canonical(v) for k,v in op.items() if k not in ['evidence','function','contract_origin','unresolved']}
    if isinstance(op,(tuple,list)):return [canonical(x) for x in op]
    return op


def operations(summary):
    return [op for op in summary['operations'] if op.get('space') in ['wire','stack'] or op['kind'] in ['nested_serializer_call','repeat','conditional','unresolved_call']]


def flatten(ops):
    return [child for op in ops for child in ([op]+flatten(op.get('operations',[])))]


def compare(psp,native,reference=None):
    left,right=operations(psp),operations(native);classes=set();details=[]
    missing=not left or not right
    unknown=bool(psp['unresolved'] or native['unresolved'] or missing or psp.get('complete') is False or native.get('complete') is False)
    if psp.get('role')=='I' and native.get('role')=='I':
        a=[o.get('length') for o in left if o['kind']=='copy'];b=[o.get('length') for o in right if o['kind']=='copy']
        if a!=b:classes.update(['identity_representation_difference','field_width_difference']);details.append({'identity_payload_widths':{'psp':a,'native':b}})
    for a,b in zip(flatten(left),flatten(right)):
        if a['kind']!=b['kind']:continue
        if a['kind']=='nested_serializer_call' and a.get('role')==b.get('role')=='I':
            ac=[c.get('length') for c in a['operations'] if c['kind']=='copy'];bc=[c.get('length') for c in b['operations'] if c['kind']=='copy']
            if ac!=bc:classes.add('identity_representation_difference')
        if a.get('byte_order')!=b.get('byte_order'):
            unknown=True;details.append({'byte_order_difference':[a.get('byte_order'),b.get('byte_order')]})
        if a.get('width')!=b.get('width'):classes.add('field_width_difference')
        if a.get('offset')!=b.get('offset'):classes.add('field_relocation')
        av,bv=a.get('value'),b.get('value')
        # Equal-width reads from the same logical object at distinct offsets.
        ar,br=ir.refs(av),ir.refs(bv)
        for x,y in zip(ar,br):
            if x[2]==y[2] and x[1]!=y[1]:classes.add('field_relocation');details.append({'source_field_locations':[x[1],y[1]],'width':x[2]})
        if a['kind']=='copy' and a.get('length')!=b.get('length'):
            if isinstance(a.get('length'),int) and isinstance(b.get('length'),int):classes.add('field_width_difference')
            else:classes.add('conditional_or_variable_length_difference')
    if len(left)!=len(right):classes.add('additional_or_omitted_fields')
    # Known source/operation differences must never disappear merely because sizes match.
    if canonical(left)!=canonical(right) and not classes:
        unknown=True;details.append({'reason':'operation/value/condition relationship not proved'})
    if any(o['kind'] in ['conditional','repeat'] for o in flatten(left+right)):
        classes.add('conditional_or_variable_length_difference');unknown=True
    if psp.get('declared_slot_bytes') is not None and native.get('declared_slot_bytes') is not None:
        def ranges(ops):
            return sorted((o['offset'],o['offset']+o.get('width',o.get('length',0))) for o in ops
                          if isinstance(o.get('offset'),int) and isinstance(o.get('width',o.get('length')),int))
        a,b=ranges(left),ranges(right)
        if a!=b and psp['declared_slot_bytes']==native['declared_slot_bytes']:
            classes.add('padding_or_alignment_difference')
            details.append({'candidate_written_ranges':{'psp':a,'native':b},'declared_slot_bytes':psp['declared_slot_bytes'],
                            'warning':'unwritten bytes are residue/preserved storage; padding semantics not inferred'})
    if unknown:classes.add('unresolved')
    if not classes and canonical(left)==canonical(right):classes.add('structurally_equivalent')
    return {'classifications':sorted(classes),'confidence':'validated_reference_fragment' if reference and not unknown else 'candidate_structural_similarity' if not unknown else 'partial_unresolved',
            'reference':reference,'details':details,'psp_operations':left,'native_operations':right,
            'unresolved':{'psp':psp['unresolved'],'native':native['unresolved']},
            'scope':'observed serialization fragment; no protocol enablement or semantic compatibility inference'}


def calibrate(normalizer):
    results=[]
    expected={'I':'identity_representation_difference','D':'structurally_equivalent','B':'field_relocation'}
    for role,classification in expected.items():
        a,b=norm.PAIRS[role];psp=normalizer.function(('psp',hex(a)));native=normalizer.function(('native',hex(b)))
        result=compare(psp,native,'existing verified '+role+' container grammar')
        left,right=result['psp_operations'],result['native_operations']
        probe=False
        if len(left)==len(right)==2 and left[0]['kind']==right[0]['kind']=='scalar_write' and left[0]['width']==right[0]['width']==2 and left[0]['byte_order']==right[0]['byte_order']=='big':
            if role=='I':probe=left[1].get('length')==8 and right[1].get('length')==16 and ir.const(left[0]['value'])==8 and ir.const(right[0]['value'])==16
            else:
                offsets=[]
                for op in [left[0],right[0]]:
                    reads=ir.refs(op['value']);offsets.append(ir.const(ir.position(reads[0][1],('arg',1))) if len(reads)==1 else None)
                probe=offsets==([18,18] if role=='D' else [160,186]) and left[1]['length']==left[0]['value'] and right[1]['length']==right[0]['value']
        result.update(name=role,expected=classification,exact_operand_probe_passed=probe,
                      passed=probe and classification in result['classifications'] and 'unresolved' not in result['classifications'],
                      known_schema_evidence=str(ROOT/'multiplayer/analysis/protocol/LOBBY_MESSAGE_MATRIX.md'))
        results.append(result)
    if all(r['passed'] for r in results):
        atlas=json.loads((LOCAL/'mpa3/atlas.json').read_text());summaries=[]
        for platform in ['psp','native']:
            record=normalizer.catalog[(platform,hex(m3.HELPERS[platform]['x']))]
            summaries.append(norm.x_fragment(normalizer,record,10,atlas['structural_primitives']['X'][platform+'_header_bytes']))
        result=compare(*summaries,reference='existing type10 producer written-byte/residue difference')
        left,right=result['psp_operations'],result['native_operations']
        probe=len(left)==len(right)==1 and left[0].get('length')==14 and right[0].get('length')==16 and all(s['declared_slot_bytes']==16 for s in summaries)
        result.update(name='X10_written_bytes',expected='padding_or_alignment_difference',exact_operand_probe_passed=probe,
                      passed=probe and 'padding_or_alignment_difference' in result['classifications'] and 'unresolved' not in result['classifications'],
                      known_schema_evidence=str(ROOT/'multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md'))
        results.append(result)
    return results


def reports(out,report,counts):
    text='# Cross-ISA serialization comparison\n\n'
    text+='Research fragments only. No compatibility or codec eligibility is inferred from equal size.\n\n'
    text+='| Reference | Automatically recovered result | PASS |\n| --- | --- | --- |\n'
    for v in report['validation']:text+=f"| {v['name']} | {', '.join(v['classifications'])} | {v['passed']} |\n"
    text+='\n| Coverage | Count |\n| --- | --- |\n'
    for key in ['function_pairs','x_subtype_pairs','normalized_functions','matrix_rows_compared','matrix_rows_with_resolved_comparison','comparisons']:
        text+=f'| {key} | {counts[key]} |\n'
    text+='\nConfidence counts: '+m3.mpa.dump(counts['confidence']).strip()+'.\n'
    text+='\nClassifications overlap: a comparison may contain several differences and unresolved operations.\n\n'
    text+='| X subtype | Classification | Confidence |\n| --- | --- | --- |\n'
    for p in report['x_subtypes']:text+=f"| {p['subtype']} | {', '.join(p['classifications'])} | {p['confidence']} |\n"
    text+='\nKnown matches validate container grammar or a selected payload fragment, not source values, route authority, membership state or whole-packet compatibility. '
    text+='For type10, the parser recovers14 PSP written bytes versus16 native written bytes in the same16-byte slot; the unwritten2 bytes are not assumed zero or safe padding.\n'
    m3.write_text(out/'SUMMARY.md',text)
    groups=collections.defaultdict(list)
    for p in report['pairs']+report['x_subtypes']:
        name=p.get('name','X subtype '+str(p.get('subtype')))
        for platform,entries in sorted(p['unresolved'].items()):
            for entry in entries:
                reason=entry['reason'];category=reason.split(':',1)[0]
                groups[category].append({'comparison':name,'platform':platform,**entry})
    m3.write(out/'unresolved.json',{'format':'mhnet-serialization-unresolved-v1','groups':dict(sorted(groups.items()))})
    lines='# Unresolved serialization operations\n\nCounts are observations across comparisons; shared helpers can recur. Exact source evidence is in unresolved.json.\n\n'
    lines+='| Reason | Observations |\n| --- | --- |\n'
    for reason,entries in sorted(groups.items()):lines+=f'| {reason} | {len(entries)} |\n'
    lines+='\nNo new extraction, disassembly, decompilation, production codec or live acquisition is required to reproduce these reports. '
    lines+='The next useful increment is targeted pcode exports for unresolved helper contracts, with explicit CFG/loop joins and complete call arguments, reusing the existing projects and ModKit. '
    lines+='Do not assign missing arguments, field meanings or packet support from these similarities.\n'
    m3.write_text(out/'UNRESOLVED.md',lines)


def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--out',type=Path,default=DEFAULT);args=ap.parse_args()
    out=args.out.resolve()
    if not out.is_relative_to(LOCAL.resolve()):ap.error('generated artifacts must remain under multiplayer/local/')
    out.mkdir(parents=True,exist_ok=True);(out/'cache').mkdir(exist_ok=True);(out/'tmp').mkdir(exist_ok=True);(out/'.mpa-output').touch()
    inputs=m3.mpa.Inputs(out)
    previous=LOCAL/'mpa3/input-cache.json'
    if previous.exists():inputs.old={**json.loads(previous.read_text()),**inputs.old}
    source_paths=sorted(p for p in HERE.glob('*') if p.is_file())
    for path in source_paths:inputs.hash(path)
    for name in ['atlas.json','overlays.json','psp-index.json','native-index.json','exports.json','verification.json']:inputs.hash(LOCAL/'mpa3'/name)
    for path in [ROOT/'multiplayer/analysis/protocol/LOBBY_MESSAGE_MATRIX.md',ROOT/'multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md']:
        inputs.hash(path)
    data=catalog(inputs)
    key=m3.fingerprint({'version':VERSION,'sources':[inputs.hash(p) for p in source_paths if p.suffix=='.py' and not p.name.startswith('test')],
                        'exports':sorted(inputs.hash(Path(r['evidence']['path']))['sha256'] for r in data.values()),
                        'semantic_inputs':[inputs.hash(LOCAL/'mpa3'/name) for name in ['atlas.json','exports.json','native-index.json']],
                        'catalog_bindings':[(list(k),r['evidence'],r['boundary_conflict'],r['module_provenance']) for k,r in sorted(data.items())]})
    def build():
        normalizer=norm.Normalizer(data);validation=calibrate(normalizer)
        # Calibration failures are published, but unresolved batches are not run under a failed model.
        if not all(v['passed'] for v in validation):return {'validation':validation,'pairs':[],'x_subtypes':[],'summaries':[]}
        pairs=[]
        for role,(a,b) in norm.PAIRS.items():
            p,n=normalizer.function(('psp',hex(a))),normalizer.function(('native',hex(b)))
            pairs.append(dict(compare(p,n,'existing '+role+' fragment' if role in ['I','D','B'] else None),
                              name=role,psp=hex(a),native=hex(b),mapping='verified helper/room correspondence',psp_evidence=p.get('evidence'),native_evidence=n.get('evidence')))
        atlas=json.loads((LOCAL/'mpa3/atlas.json').read_text())
        for row in atlas['lobby_rows']:
            mapping=row['producer_consumer']
            candidates=list(itertools.product(mapping['psp_constructors'],mapping['native_constructors']))
            for i,(a,b) in enumerate(candidates):
                p,n=normalizer.function(('psp',hex(int(a,16)))),normalizer.function(('native',hex(int(b,16))))
                pairs.append(dict(compare(p,n),name=f'row{row["matrix_index"]}:producer:{i}',matrix_row=row['matrix_index'],
                                  psp=hex(int(a,16)),native=hex(int(b,16)),mapping='same verified matrix row; variants not assumed semantically identical',
                                  psp_evidence=p.get('evidence'),native_evidence=n.get('evidence')))
            a,b=mapping['psp_receiver'],mapping['native_receiver'];p,n=normalizer.function(('psp',hex(int(a,16)))),normalizer.function(('native',hex(int(b,16))))
            pairs.append(dict(compare(p,n),name=f'row{row["matrix_index"]}:consumer',matrix_row=row['matrix_index'],psp=a,native=b,
                              mapping='verified receiver correspondence',psp_evidence=p.get('evidence'),native_evidence=n.get('evidence')))
        x=[]
        for subtype in atlas['automated_discovery']['counts']['x_subtype_values']:
            summaries=[]
            for platform in ['psp','native']:
                header=atlas['structural_primitives']['X'][platform+'_header_bytes']
                record=data.get((platform,hex(m3.HELPERS[platform]['x'])))
                summaries.append(norm.x_fragment(normalizer,record,subtype,header) if record else {'operations':[],'unresolved':[{'reason':'missing X export'}],'complete':False})
            x.append(dict(compare(*summaries),subtype=subtype,psp_summary=summaries[0],native_summary=summaries[1],
                          mapping='shared X type value; carrier/semantic equivalence not assumed'))
        return {'validation':validation,'pairs':pairs,'x_subtypes':x,'summaries':[dict(value,key=list(key)) for key,value in sorted(normalizer.cache.items())]}
    report=m3.cached(out/'cache'/f'{key}.json',key,build)
    m3.write(out/'comparisons.json',dict(format='mhnet-cross-isa-comparison-v1',**{k:v for k,v in report.items() if k!='summaries'}))
    m3.write(out/'normalized.json',{'format':'mhnet-serialization-ir-v1','functions':report['summaries'],'x_subtypes':report['x_subtypes']})
    m3.write(out/'validation.json',{'passed':all(v['passed'] for v in report['validation']),'reference_cases':report['validation']})
    all_pairs=report['pairs']+report['x_subtypes']
    counts={'matrix_rows':38,'matrix_rows_compared':len({p['matrix_row'] for p in report['pairs'] if 'matrix_row' in p}),
            'matrix_rows_with_resolved_comparison':len({p['matrix_row'] for p in report['pairs'] if 'matrix_row' in p and 'unresolved' not in p['classifications']}),
            'function_pairs':len(report['pairs']),'x_subtype_pairs':len(report['x_subtypes']),'normalized_functions':len(report['summaries']),
            'reference_cases_passed':sum(v['passed'] for v in report['validation']),
            'comparisons':len(all_pairs),'classifications':dict(sorted(collections.Counter(c for p in all_pairs for c in p['classifications']).items())),
            'confidence':dict(sorted(collections.Counter(p['confidence'] for p in all_pairs).items()))}
    atlas=json.loads((LOCAL/'mpa3/atlas.json').read_text());atlas['format']='mhnet-mpa-atlas-v3'
    atlas['cross_isa_serialization']={'format':'mhnet-cross-isa-comparison-v1','counts':counts,
                                    'comparisons':str(out/'comparisons.json'),'normalized':str(out/'normalized.json'),
                                    'validation':str(out/'validation.json'),'production_support_unchanged':True}
    atlas['cross_isa_serialization']['matrix_comparison_index']={str(i):[p['name'] for p in report['pairs'] if p.get('matrix_row')==i] for i in range(38)}
    m3.write(out/'atlas.json',atlas);m3.write(out/'coverage.json',counts)
    reports(out,report,counts)
    m3.write(out/'provenance.json',{'format':'mhnet-mpa4-provenance-v1','inputs':inputs.entries,
                                   'cache':str(out/'cache'/f'{key}.json'),'stage4d12_physical_acceptance':'PENDING'})
    inputs.save();print(m3.mpa.dump(counts))
    if not all(v['passed'] for v in report['validation']):raise SystemExit('Calibration failed; see validation.json. No unresolved-family batch was attempted.')


if __name__=='__main__':main()
