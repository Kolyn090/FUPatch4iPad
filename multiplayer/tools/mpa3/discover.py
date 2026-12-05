#!/usr/bin/env python3
"""MPA.3 orchestration. All instruction analysis is performed by ModKit or Ghidra."""
import argparse
import bisect
import collections
import importlib.metadata
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'mpa'))
import run as mpa

ROOT, LOCAL = mpa.ROOT, mpa.LOCAL
DEFAULT = LOCAL/'mpa3'
US_ELF = '106f796cb72e5c092a70c0a505839b5a55205c9ccb1cdd54db231f76e2a5b12e'
NATIVE_SHA = '25ff0f7ea91f58b2e1531080d9a9c55e9363f7a66031b1da89abf193826f92b4'
DATA_SHA = 'd7e5b5cebe07fe00ae1167ed6779f8a6d246ffe35842878a1aeadbee48ac89f5'
HELPERS = {'psp': {'selector':0x088afe90, 'x':0x0889d8a8},
           'native': {'selector':0x10000e5cc, 'x':0x1002293a0}}
HEX = lambda n: f'0x{n:x}'


def write(path, value):
    text = mpa.dump(value)
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


def write_text(path, text):
    if not path.exists() or path.read_text()!=text:path.write_text(text)


def cached(path, fingerprint, make):
    if path.exists():
        old = json.loads(path.read_text())
        if old.get('fingerprint') == fingerprint:
            return old['result']
    result = make()
    write(path, {'fingerprint':fingerprint, 'result':result})
    return result


def fingerprint(value):
    return mpa.digest(mpa.dump(value).encode())


def number(s):
    return int(s,16) if s.lower().startswith('0x') else int(s,10)


def extraction(out, inputs, recomp, data):
    elf = LOCAL/'psp/EBOOT.ELF'
    provenance = [inputs.hash(elf), inputs.hash(data), inputs.hash(recomp/'tools/re/databin.py')]
    if provenance[0]['sha256'] != US_ELF or provenance[1]['sha256'] != DATA_SHA:
        raise ValueError('ULUS10391 input profile mismatch; do not assume another region is compatible')
    dest, log = out/'overlays', out/'extraction.log'
    if not log.exists() and not dest.exists():
        dest.mkdir()
        with log.open('w') as stream:
            subprocess.run([sys.executable,'-B',str(recomp/'tools/re/databin.py'),str(elf),str(data),'overlays',str(dest)],check=True,stdout=stream)
    if not log.exists() or not dest.exists():
        raise ValueError('incomplete extraction cache; retain it for inspection instead of overwriting')
    records = []
    for line in log.read_text().splitlines():
        match = re.fullmatch(r'file\s+(\d+)\s+(\S+)\s+([0-9A-F]{8}) at ([0-9A-F]{8}), (\d+) bytes',line)
        if not match:
            continue
        index,name,h,load,size = match.groups(); load=int(load,16)
        slots={0x09a5f300:1,0x09c19100:2,0x09d1a280:3,0x09d63100:4}
        if load not in slots: raise ValueError('unexpected US overlay load address')
        path = dest/f'slot{slots[load]}_{h}.bin'
        raw=path.read_bytes()
        magic,ident,base,text,initialized,bss,ctor0,ctor1=struct.unpack_from('<4sIIIIIII',raw)
        if magic!=b'MWo3' or base!=load or len(raw)!=int(size) or 64+text+initialized!=len(raw) or text%4:
            raise ValueError(f'invalid cached overlay {path}')
        if raw[32:64].split(b'\0')[0].decode('ascii')!=name: raise ValueError('overlay name collision')
        records.append({'toc_index':int(index),'name':name,'slot':slots[load],'id':ident,'load':HEX(load),
                        'text_start':HEX(load+64),'text_bytes':text,'data_bytes':initialized,'bss_bytes':bss,
                        'constructors':[HEX(ctor0),HEX(ctor1)],'source_fnv1a':h,'binary':inputs.hash(path)})
    match=re.search(r'^(\d+) overlays$',log.read_text(),re.M)
    if not match or len(records)!=int(match[1]) or len(records)!=len(list(dest.glob('*.bin'))):
        raise ValueError('extraction inventory/log/file count does not reconcile')
    if len({r['binary']['path'] for r in records})!=len(records):
        raise ValueError('extractor filename alias: possible lost data variant; requires selective recovery')
    result={'format':'mhnet-overlay-index-v1','product':'ULUS10391','inputs':provenance,
            'cache_origin':'existing extraction log and files, validated against pinned input profile',
            'extractor':'external FreedomUniteRecomp/tools/re/databin.py; no resource extraction',
            'overlays':records}
    write(out/'overlays.json',result)
    return result


def sections(text):
    """Preserve exported function identity and line evidence; no instruction decoding."""
    matches=list(re.finditer(r'^=== (?:0x)?([0-9a-fA-F]{7,16})[^\n]*===\s*$',text,re.M))
    for i,m in enumerate(matches):
        yield int(m[1],16),text[m.end():matches[i+1].start() if i+1<len(matches) else len(text)],text[:m.start()].count('\n')+1


def arguments(text, start):
    depth=0; begin=start; result=[]
    for i in range(start,len(text)):
        c=text[i]
        if c=='(':depth+=1
        elif c==')':
            if depth==0: return result+[text[begin:i].strip()]
            depth-=1
        elif c==',' and depth==0: result.append(text[begin:i].strip());begin=i+1
    return []


def cached_exports(out, inputs):
    files=[]
    # Reuse saved decompilations; logs without a function export are not analysis inputs.
    for directory in sorted(LOCAL.glob('stage*')):
        for path in sorted(directory.glob('*.txt')):
            if path.stat().st_size>8_000_000:continue
            text=path.read_text(errors='replace')
            if re.search(r'^=== (?:0x)?[0-9a-fA-F]{7,16}[^\n]*===\s*$',text,re.M):files.append((path,text))
    result=[]
    for path,text in files:
        source=inputs.hash(path)
        key=fingerprint({'input':source,'export_parser_version':2})
        def parse():
            rows=[]
            for address,body,line in sections(text):
                platform='native' if 0x100000000<=address<0x200000000 else 'psp' if 0x08800000<=address<0x0a000000 else None
                if not platform:continue
                calls=[]
                for match in re.finditer(r'(?:func_0x|FUN_)([0-9a-fA-F]{7,16})\s*\(',body):
                    if match.start()<body.find('{'):continue  # function signature, not a recursive call
                    args=arguments(body,match.end())
                    calls.append({'target':HEX(int(match[1],16)),
                        'constant_arguments':[number(a) if re.fullmatch(r'(?:0x[0-9a-fA-F]+|\d+)',a) else None for a in args],
                        'line':line+body[:match.start()].count('\n')+1})
                # Explicit X dispatch cases only. Other switches remain uninterpreted candidates.
                cases=[]
                if address==HELPERS[platform]['x']:
                    switch=re.search(r'switch\s*\(param_3\)\s*\{',body)
                    if switch:
                        depth=1
                        for token in re.finditer(r'\{|\}|\bcase\s+(0x[\da-fA-F]+|\d+)\s*:',body[switch.end():]):
                            if token[0]=='{':depth+=1
                            elif token[0]=='}':depth-=1
                            elif depth==1:cases.append(number(token[1]))
                            if depth==0:break
                rows.append({'platform':platform,'entry':HEX(address),'calls':calls,'x_cases':sorted(set(cases)),
                             'switch_count':len(re.findall(r'\bswitch\s*\(',body)),
                             'evidence':{'path':str(path),'line':line},'binary_binding':'legacy export; see its original provenance'})
            return rows
        result.extend(cached(out/'export-cache'/f'{key}.json',key,parse))
    write(out/'exports.json',result)
    return result


from mips_backend import mips_index


def native_bounds(inputs):
    meta_path=LOCAL/'stage3a/metadata.json';inputs.hash(meta_path)
    starts=json.loads(meta_path.read_text())['starts']
    bounds={a:b-1 for a,b in zip(starts,starts[1:])}
    corrections=[]
    for path in sorted((LOCAL/'stage4d1').glob('native*-addresses.txt')):
        inputs.hash(path)
        for line in path.read_text().splitlines():
            fields=line.split()
            if len(fields)==2 and all(re.fullmatch('[0-9a-fA-F]+',f) for f in fields):
                a,b=(int(f,16) for f in fields)
                if a<=b:
                    bounds[a]=b;corrections.append({'start':a,'end':b,'path':str(path)})
    for c in corrections:
        for start in list(bounds):
            if c['start']<start<=c['end']:del bounds[start]
    return bounds,corrections


def dispatch_tables(out, inputs, matrix):
    from mhfu.eboot import Eboot
    elf=LOCAL/'psp/EBOOT.ELF';psp_image=Eboot.from_path(elf)
    native_path=LOCAL/'ios/MH Unite';raw=native_path.read_bytes()
    meta_path=LOCAL/'stage3a/metadata.json';meta=json.loads(meta_path.read_text())
    def read(va,n):
        seg=next(s for s in meta['segments'] if s['vm']<=va and va+n<=s['vm']+s['filesize'])
        off=va-seg['vm']+seg['offset'];return raw[off:off+n]
    rows=[]
    for platform,first,second,kind,handlers,width in [
            ('psp',0x089b296c,0x089b2994,0x089b29bc,0x089b29e4,4),
            ('native',0x1004be2f4,0x1004be31a,0x1004be340,0x100619370,8)]:
        get=lambda va,n:psp_image.read(va,n) if platform=='psp' else read(va,n)
        for i,seed in enumerate(matrix):
            key=get(first+i,1)[0]*256+get(second+i,1)[0]
            k=get(kind+i,1)[0];handler=int.from_bytes(get(handlers+i*width,width),'little')
            if key!=int(seed['key'],16) or k!=seed['kind'] or handler!=int(seed[platform+'_receiver'],16):
                raise ValueError(f'{platform} dispatch table differs from seed row {i}; retain mismatch for review')
            rows.append({'platform':platform,'row':i,'id':f'0x{key:04x}','kind':k,'family':seed['family'],
                         'consumer':HEX(handler),'confidence':'binary table revalidated against verified matrix',
                         'evidence':{'binary':inputs.hash(elf if platform=='psp' else native_path),
                                     'key_bytes':[HEX(first+i),HEX(second+i)],'kind':HEX(kind+i),'handler':HEX(handlers+i*width)},
                         'unresolved':['table identity does not establish body compatibility or runtime state']})
    write(out/'dispatch.json',{'format':'mhnet-dispatch-index-v1','entries':rows})
    return rows


def native_assembly(out, inputs, bounds, seeds):
    """Index cached disassembler output; verify branch bytes, without redisassembling."""
    path=LOCAL/'stage3a/disassembly.txt';binary=LOCAL/'ios/MH Unite'
    identity=[inputs.hash(path),inputs.hash(binary),inputs.hash(LOCAL/'stage3a/metadata.json')]
    key=fingerprint({'inputs':identity,'bounds':bounds,'parser_version':1,'seeds':sorted(seeds)})
    def parse():
        raw=binary.read_bytes();meta=json.loads((LOCAL/'stage3a/metadata.json').read_text());starts=sorted(bounds)
        refs=[];rejected=[]
        for line_no,line in enumerate(path.read_text(errors='replace').splitlines(),1):
            match=re.fullmatch(r'([0-9a-f]+):\s*(bl|b)\s+0x([0-9a-f]+)\s*',line)
            if not match:continue
            site,target=int(match[1],16),int(match[3],16)
            segment=next((s for s in meta['segments'] if s['vm']<=site and site+4<=s['vm']+s['filesize']),None)
            if segment is None:continue
            offset=site-segment['vm']+segment['offset']
            encoded=(0x94000000 if match[2]=='bl' else 0x14000000)|(((target-site)>>2)&0x3ffffff)
            if struct.unpack_from('<I',raw,offset)[0]!=encoded:
                rejected.append({'site':HEX(site),'line':line_no,'error':'cached branch differs from current executable'});continue
            i=bisect.bisect_right(starts,site)-1;entry=starts[i] if i>=0 else None
            if entry is None or site>bounds[entry]:continue
            if match[2]=='b' and entry<=target<=bounds[entry]:continue
            refs.append({'site':HEX(site),'target':HEX(target),'function':HEX(entry),
                         'kind':'call' if match[2]=='bl' else 'tail_branch_candidate','line':line_no})
        selected={int(r['function'],16) for r in refs if int(r['target'],16) in seeds}
        selected.update(int(r['function'],16) for r in refs if int(r['target'],16) in selected)
        return {'source':identity,'functions':len(bounds),'direct_references':refs,'rejected':rejected,
                'selected_functions':[HEX(n) for n in sorted(selected)],
                'seed_references':[r for r in refs if int(r['function'],16) in selected]}
    result=cached(out/'native-assembly-cache'/f'{key}.json',key,parse)
    write(out/'native-references.json',result)
    return result


def psp(out, inputs, inventory, modkit, matrix):
    from mhfu.eboot import Eboot
    seeds=set(HELPERS['psp'].values())
    for row in matrix:
        seeds.update(int(a,16) for a in row['psp_constructors'])
        seeds.add(int(row['psp_receiver'],16))
    engine=[inputs.hash(modkit/'packages/mhfu/src/mhfu'/n) for n in ['mips.py','memory.py','eboot.py','overlay.py']]
    engine.append(inputs.hash(HERE/'mips_backend.py'))
    versions={n:importlib.metadata.version(n) for n in ['rabbitizer','mhfu','ppsspp-debug','pyelftools']}
    elf=LOCAL/'psp/EBOOT.ELF'; resident=Eboot.from_path(elf)
    paths=[elf]+[Path(r['binary']['path']) for r in inventory['overlays']]
    results=[]
    for i,path in enumerate(paths):
        key=fingerprint({'input':inputs.hash(path),'engine':engine,'versions':versions,'seeds':sorted(seeds),'resident':inputs.hash(elf)})
        dest=out/'mips-cache'/f'{key}.json'
        was=dest.exists()
        result=cached(dest,key,lambda:mips_index(path,resident,seeds))
        results.append({'module':str(path),'index':str(dest),'sha256':inputs.hash(path)['sha256'],
                        'functions':len(result['functions']),'direct_calls':len(result['direct_calls']),
                        'detailed_functions':len(result['seed_neighborhood'])})
        if not was: print(f'ModKit {i+1}/{len(paths)}: {path.name}',flush=True)
    write(out/'psp-index.json',{'format':'mhnet-mips-index-v1','versions':versions,'modules':results})
    return results


def native(out, inputs, matrix, exports, ghidra, java):
    binary=LOCAL/'ios/MH Unite'; metadata=LOCAL/'stage3a/metadata.json'
    if inputs.hash(binary)['sha256']!=NATIVE_SHA:raise ValueError('native executable differs from the existing analysis profile')
    bounds,corrections=native_bounds(inputs)
    seeds=set(HELPERS['native'].values())
    for row in matrix:
        seeds.update(int(a,16) for a in row['native_constructors']);seeds.add(int(row['native_receiver'],16))
    assembly=native_assembly(out,inputs,bounds,seeds)
    seeds.update(int(a,16) for a in assembly['selected_functions'])
    # Existing exports are consumed directly. Decompile only previously unexported callers.
    known={int(r['entry'],16) for r in exports if r['platform']=='native' and int(r['entry'],16) in bounds}
    write_text(out/'native-bounds.txt',''.join(f'{a:x} {b:x}\n' for a,b in sorted(bounds.items())))
    write_text(out/'native-seeds.txt',''.join(f'{a:x}\n' for a in sorted(seeds)))
    write_text(out/'native-known.txt',''.join(f'{a:x}\n' for a in sorted(known)))
    identity=[inputs.hash(p) for p in [binary,metadata,HERE/'AtlasExport.java',out/'native-bounds.txt',out/'native-seeds.txt',out/'native-known.txt']]
    project=LOCAL/'stage3a/ghidra-project/Focused.gpr'
    # Hash the read-only project database as well as exports and executable.
    identity.extend(inputs.hash(p) for p in sorted(project.with_suffix('.rep').rglob('*')) if p.is_file())
    identity.append(inputs.hash(ghidra/'Ghidra/Framework/Utility/lib/Utility.jar'))
    identity.append(inputs.hash(java))
    key=fingerprint(identity); dest=out/'native-cache'/f'{key}.jsonl'
    if not dest.exists():
        command=[str(java),'-Xmx3G','-Djava.awt.headless=true','-Djava.system.class.loader=ghidra.GhidraClassLoader',
                 '-Dapplication.settingsdir='+str(out/'ghidra-settings'),'-Djava.io.tmpdir='+str(out/'tmp'),
                 '-cp',str(ghidra/'Ghidra/Framework/Utility/lib/Utility.jar'),'ghidra.Ghidra','ghidra.app.util.headless.AnalyzeHeadless',
                 str(project.parent),'Focused','-process','MH Unite','-noanalysis','-readOnly','-log',str(out/'ghidra.log'),
                 '-scriptlog',str(out/'ghidra-script.log'),'-scriptPath',str(HERE),'-postScript','AtlasExport.java',
                 str(out/'native-bounds.txt'),str(out/'native-seeds.txt'),str(dest)+'.partial',str(out/'native-known.txt')]
        with (out/'native-console.log').open('w') as log:
            subprocess.run(command,stdout=log,stderr=log,check=True)
        partial=Path(str(dest)+'.partial')
        if not partial.exists():raise RuntimeError('Ghidra export failed; see native-console.log')
        # Require explicit completion; headless can return 0 after a script error.
        rows=[json.loads(s) for s in partial.read_text().splitlines()]
        if not rows or rows[-1].get('complete') is not True:raise RuntimeError('incomplete native export')
        partial.rename(dest)
    rows=[json.loads(s) for s in dest.read_text().splitlines()]
    write(out/'native-index.json',{'format':'mhnet-native-index-v1','cache':str(dest),'inputs':identity,
                                 'prepared_function_corrections':corrections,'records':rows})
    return rows,dest


def assemble(out, matrix, exports, modules, native_records, native_path, dispatch, bounds):
    baseline=json.loads((LOCAL/'mpa2/atlas.json').read_text())
    annotations={r['matrix_index']:r for r in baseline['lobby_rows']}
    codec_path=ROOT/'multiplayer/mhnet/src/lobby_codec.cpp';codec_source=codec_path.read_text()
    allowed=re.search(r'const bool allowed = (.*?);',codec_source,re.S)
    supported_x=sorted({int(n) for n in re.findall(r'type == (\d+)',allowed[1])})
    candidates=[]; switches=[]; unresolved=[]
    known={p:{int(a,16) for row in matrix for a in row[p+'_constructors']} for p in ['psp','native']}
    by_ctor={p:collections.defaultdict(list) for p in known}
    for p in known:
        for row in matrix:
            for a in row[p+'_constructors']:by_ctor[p][int(a,16)].append(row)

    def calls(platform,entry,calls,evidence,provenance):
        for call in calls:
            if not call.get('target'):continue
            target=int(call['target'],16);args=call.get('constant_arguments',[])
            if target==HELPERS[platform]['selector']:
                selector=args[1] if len(args)>1 else None
                row=next((r for r in matrix if r['index']==selector),None)
                obj={'platform':platform,'role':'producer','function':entry,'selector':selector,
                     'id':row['key'].lower() if row else None,'kind':row['kind'] if row else None,
                     'family':row['family'] if row else None,'subtype':None,'call':call,
                     'evidence':evidence,'provenance':provenance,'confidence':'constant selector into seeded builder' if row else 'unresolved builder selector',
                     'disposition':'previously_verified_location' if int(entry,16) in known[platform] else 'new_candidate_location',
                     'structure':row['body'] if row else None,
                     'codec_coverage':annotations[row['index']]['codec_support'] if row else None,
                     'routing_and_state':annotations[row['index']]['routing_and_state'] if row else None,
                     'header_bytes':annotations[row['index']]['header_bytes'] if row else None,
                     'unresolved':['runtime route, state and semantic compatibility are not established by a call reference']}
                candidates.append(obj)
                if row is None:unresolved.append(obj)
            elif target==HELPERS[platform]['x']:
                subtype=args[2] if len(args)>2 else None
                obj={'platform':platform,'role':'x_producer_reference','function':entry,'id':None,'possible_carriers':['0x6402','0x6404'],
                     'subtype':subtype,'call':call,'evidence':evidence,'provenance':provenance,
                     'confidence':'constant X producer argument' if subtype is not None else 'X producer reference; subtype unresolved',
                     'codec_coverage':{'type_in_current_allowlist':subtype in supported_x,
                                       'evidence':str(codec_path),'note':'carrier, payload shape, identity, routing and state gates still apply'},
                     'structure':{'grammar':'D + X','psp_x_header_bytes':12,'native_x_header_bytes':20,
                                  'payload_layout':None,'source':'existing atlas structural primitives'},
                     'disposition':'new_candidate_reference','unresolved':['actual carrier and route depend on calling context']}
                candidates.append(obj)
                if subtype is None:unresolved.append(obj)
            elif target in by_ctor[platform] and int(entry,16) not in known[platform]:
                candidates.append({'platform':platform,'role':'constructor_caller','function':entry,'id':None,
                    'possible_rows':[r['index'] for r in by_ctor[platform][target]],'subtype':None,'call':call,
                    'evidence':evidence,'provenance':provenance,'confidence':'direct call to known constructor; not a serialization proof',
                    'disposition':'new_candidate_reference'})

    for r in exports:
        if r['platform']=='native' and int(r['entry'],16) not in bounds:
            unresolved.append({'platform':'native','function':r['entry'],'evidence':r['evidence'],
                               'error':'historical export conflicts with current prepared function boundaries; excluded from discovery counts',
                               'historical_constant_arguments':[c['constant_arguments'] for c in r['calls'] if c['target'] in [HEX(n) for n in HELPERS['native'].values()]]})
            continue
        calls(r['platform'],r['entry'],r['calls'],r['evidence'],r['binary_binding'])
        if r['x_cases']:switches.append({'platform':r['platform'],'function':r['entry'],'subtypes':r['x_cases'],
                                        'evidence':r['evidence'],'confidence':'explicit outer X dispatch cases in cached Ghidra C'})
    for module in modules:
        data=json.loads(Path(module['index']).read_text())['result']
        for r in data['seed_neighborhood']:
            ev={'path':module['index'],'function':r['entry']}
            calls('psp',r['entry'],r['calls'],ev,{'module':module['module'],'sha256':module['sha256']})
            if r.get('error'):unresolved.append({'platform':'psp','function':r['entry'],'evidence':ev,'error':r['error']})
            for sw in r['switches']:switches.append({'platform':'psp','function':r['entry'],'evidence':ev,'table':sw,
                                                    'confidence':'ModKit switch-table candidate; selector meaning unresolved'})
    assembly=json.loads((out/'native-references.json').read_text())
    valid_sites={(int(c['site'],16),int(c['target'],16)) for c in assembly['direct_references']}
    interesting_targets=set(HELPERS['native'].values())|set(by_ctor['native'])
    unrelated_unvalidated=0
    for line,r in enumerate(native_records,1):
        ev={'path':str(native_path),'line':line}
        validated=[]
        for call in r.get('calls',[]):
            if (int(call['site'],16),int(call['target'],16)) in valid_sites:validated.append(call)
            elif int(call['target'],16) in interesting_targets:
                unresolved.append({'platform':'native','function':r['entry'],'evidence':ev,'call':call,
                                   'error':'pcode call lacks a matching byte-validated cached branch; excluded'})
            else:unrelated_unvalidated+=1
        if 'entry' in r:calls('native',r['entry'],validated,ev,'native executable/project pinned in native-index.json')
        if 'WARNING' in r.get('c',''):
            unresolved.append({'platform':'native','function':r['entry'],'evidence':ev,
                               'error':'Ghidra decompilation warning; constants remain candidates, not a verified layout'})
        for match in re.finditer(r'\bswitch\s*\(([^\n]+)\)\s*\{',r.get('c','')):
            switches.append({'platform':'native','function':r['entry'],'evidence':ev,
                             'selector_expression':match[1],'confidence':'uninterpreted switch in newly exported Ghidra C'})
        if r.get('error'):unresolved.append({'platform':'native','function':r['entry'],'error':r['error'],'evidence':{'path':str(native_path),'line':line}})
    # Deduplicate identical exported observations without dropping evidence from different files/modules.
    candidates=sorted({fingerprint(c):c for c in candidates}.values(),key=lambda c:(c['platform'],c['function'],c['role'],mpa.dump(c['evidence']),mpa.dump(c['call'])))
    ids=sorted({c['id'] for c in candidates if c.get('id')} | {r['id'] for r in dispatch})
    matrix_ids={r['key'].lower() for r in matrix}
    subtypes=sorted({s for sw in switches for s in sw.get('subtypes',[])} | {c['subtype'] for c in candidates if c.get('subtype') is not None})
    coverage=[]
    for row in matrix:
        found={p:sorted({c['function'] for c in candidates if c['platform']==p and c.get('selector')==row['index'] and c['role']=='producer'}) for p in known}
        coverage.append({'row':row['index'],'id':row['key'],'kind':row['kind'],'discovered_producers':found,
                         'verified_producers':{p:row[p+'_constructors'] for p in known},
                         'consumer_seeds':{p:row[p+'_receiver'] for p in known},
                         'note':'seeded dispatch identity; not newly verified packet support'})
    packet_rows={c['selector'] for c in candidates if c['role']=='producer' and c.get('id')}
    counts={'matrix_rows':len(matrix),'matrix_unique_ids':len(matrix_ids),'producer_rows_rediscovered':len(packet_rows),
            'producer_rows_by_platform':{p:len({c['selector'] for c in candidates if c['role']=='producer' and c['platform']==p and c.get('id')}) for p in known},
            'discovered_unique_packet_ids':len(ids),'new_packet_ids_outside_matrix':len(set(ids)-matrix_ids),
            'discovered_x_subtype_values':len(subtypes),'x_subtype_values':subtypes,
            'x_subtype_values_by_platform':{p:sorted({s for sw in switches if sw['platform']==p for s in sw.get('subtypes',[])} | {c['subtype'] for c in candidates if c['platform']==p and c.get('subtype') is not None}) for p in known},
            'currently_allowlisted_x_subtypes':supported_x,
            'candidate_observations':len(candidates),'unique_candidate_locations':len({(c['platform'],c['provenance'].get('sha256','resident') if isinstance(c['provenance'],dict) else 'resident',c['function'],c['role']) for c in candidates}),
            'new_producer_locations':len({(c['platform'],c['function']) for c in candidates if c['disposition']=='new_candidate_location' and c.get('id')}),
            'dispatch_entries_revalidated':len(dispatch),'consumer_rows_revalidated':len({r['row'] for r in dispatch}),
            'psp_modules':len(modules),'psp_overlays':len(modules)-1,
            'psp_functions':sum(m['functions'] for m in modules),'psp_direct_call_references':sum(m['direct_calls'] for m in modules),
            'psp_detailed_functions':sum(m['detailed_functions'] for m in modules),'switch_observations':len(switches),
            'native_functions_indexed':assembly['functions'],'native_direct_references':len(assembly['direct_references']),
            'native_cached_branches_rejected':len(assembly['rejected']),
            'native_exported_functions_reused':sum(bool(r.get('reused_cached_export')) for r in native_records),
            'native_functions_newly_exported':sum('c' in r for r in native_records),
            'native_decompilations_with_warnings':sum('WARNING' in r.get('c','') for r in native_records),
            'unrelated_native_pcode_calls_not_bound_to_cached_branches':unrelated_unvalidated,
            'unresolved_observations':len(unresolved)}
    discovery={'format':'mhnet-discovery-v1','counts':counts,'packet_ids':ids,'coverage':coverage,
               'candidates':candidates,'dispatch_entries':dispatch,'switches':switches,'unresolved':unresolved,
               'restrictions':['static candidates are not verified schemas or codec support',
                               'X subtype counts are numeric values, not carrier/subtype Cartesian products',
                               'no packet ID inferred from unrelated immediate constants',
                               'ModKit heuristic function boundaries and switch-table slots can include false positives']}
    write(out/'discovery.json',discovery)
    baseline['format']='mhnet-mpa-atlas-v2';baseline['automated_discovery']=discovery
    write(out/'atlas.json',baseline)
    write(out/'coverage.json',{'counts':counts,'rows':coverage,'unresolved':unresolved})
    new={ (c['platform'],c['function'],c.get('id')):c for c in candidates if c['disposition']=='new_candidate_location' and c.get('id')}
    report='# Candidate and unresolved-schema report\n\n'
    report+='These are newly indexed locations relative to the verified matrix, not newly supported packets.\n\n'
    report+='| Platform | Function | ID / selector | Evidence |\n| --- | --- | --- | --- |\n'
    for c in sorted(new.values(),key=lambda c:(c['platform'],c['function'])):
        report+=f"| {c['platform']} | {c['function']} | {c['id']} / {c['selector']} | {c['evidence']} |\n"
    report+='\nUnrecovered ordinary producer rows: '+', '.join(str(r['index'])+' ('+r['key']+')' for r in matrix if r['index'] not in packet_rows)+'.\n'
    report+='\nX subtype candidates outside the current codec type allowlist: '+', '.join(str(n) for n in subtypes if n not in supported_x)+'. Payload grammar and platform/state compatibility remain unresolved.\n'
    report+='\n| Unresolved category | Observations |\n| --- | --- |\n'
    for reason,n in sorted(collections.Counter(r.get('error',r.get('confidence','unknown')) for r in unresolved).items()):report+=f'| {reason} | {n} |\n'
    report+='\nExact module hashes, sites, source lines, conflicting historical exports, switch tables and default-slot caveats are retained in discovery.json and coverage.json.\n'
    (out/'CANDIDATES.md').write_text(report)
    (out/'SUMMARY.md').write_text('# MPA.3 static discovery\n\n'+''.join(f'- {k}: {v}\n' for k,v in counts.items())+
        '\nPreviously verified 38-row findings are preserved separately in atlas.json. Discovery is candidate evidence; no new codec or physical acceptance.\n'+
        '\nSee discovery.json for exact evidence locations and unresolved calls; native-index.json and psp-index.json bind module/function provenance.\n')
    return counts


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('command',choices=['extract','discover','all'],nargs='?',default='all')
    ap.add_argument('--out',type=Path,default=DEFAULT)
    ap.add_argument('--recomp',type=Path,default=ROOT.parent/'FreedomUniteRecomp')
    ap.add_argument('--modkit',type=Path,default=Path(os.environ.get('MODKIT_ROOT',ROOT.parent/'modkit')))
    ap.add_argument('--data',type=Path,default=Path('/Users/kolynlin/Files/MHFU/DATA.BIN'))
    ap.add_argument('--ghidra',type=Path,default=ROOT.parent/'ghidra_12.2_PUBLIC')
    ap.add_argument('--java',type=Path,default=ROOT.parent/'jdk-25.0.5.1+2/Contents/Home/bin/java')
    args=ap.parse_args();out=args.out.resolve()
    if not out.is_relative_to(LOCAL.resolve()):ap.error('generated artifacts must remain under multiplayer/local/')
    out.mkdir(parents=True,exist_ok=True)
    (out/'.mpa-output').touch(exist_ok=True)
    for d in ['export-cache','mips-cache','native-cache','native-assembly-cache','tmp']: (out/d).mkdir(exist_ok=True)
    inputs=mpa.Inputs(out)
    for prior in ['mpa1','mpa2']:
        path=LOCAL/prior/'input-cache.json'
        if path.exists():inputs.old={**json.loads(path.read_text()),**inputs.old}
    matrix=json.loads(mpa.MATRIX.read_text());inputs.hash(mpa.MATRIX)
    inputs.hash(LOCAL/'mpa2/atlas.json');inputs.hash(ROOT/'multiplayer/mhnet/src/lobby_codec.cpp')
    for path in sorted(HERE.glob('*')):
        if path.is_file():inputs.hash(path)
    if (DEFAULT/'dependency-setup/inventory.json').exists():inputs.hash(DEFAULT/'dependency-setup/inventory.json')
    inventory=extraction(out,inputs,args.recomp,args.data)
    inputs.save()
    if args.command=='extract':print(f'{len(inventory["overlays"])} executable overlays indexed');return
    exports=cached_exports(out,inputs);inputs.save()
    modules=psp(out,inputs,inventory,args.modkit,matrix);inputs.save()
    native_records,path=native(out,inputs,matrix,exports,args.ghidra,args.java);inputs.save()
    dispatch=dispatch_tables(out,inputs,matrix);bounds,_=native_bounds(inputs)
    counts=assemble(out,matrix,exports,modules,native_records,path,dispatch,bounds)
    write(out/'provenance.json',{'format':'mhnet-mpa3-provenance-v1','head':mpa.git('rev-parse','HEAD'),
        'reference_heads':{str(p):subprocess.check_output(['git','-C',str(p),'rev-parse','HEAD'],text=True).strip() for p in [args.modkit,args.recomp]},
        'inputs':inputs.entries,'analysis_scope':'seeded static discovery, no runtime acquisition or production modification',
        'stage4d12_physical_acceptance':'PENDING'})
    inputs.save();print(mpa.dump(counts))


if __name__=='__main__':main()
