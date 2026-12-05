#!/usr/bin/env python3
"""MPA.1: deterministic offline serializer atlas and actual-codec corpus replay."""
from pathlib import Path
import argparse, collections, hashlib, json, os, re, struct, subprocess, sys
sys.dont_write_bytecode=True
import context as context_tools
import reference as reference_tools

ROOT = Path(__file__).resolve().parents[3]
BASELINE = 'f16c752'
LOCAL = ROOT/'multiplayer/local'
MATRIX = ROOT/'multiplayer/local/stage3d/lobby-matrix.json'
DOCS = ROOT/'multiplayer/analysis/protocol'


def dump(value):
    return json.dumps(value, sort_keys=True, indent=2, ensure_ascii=False)+'\n'


def digest(data):
    return hashlib.sha256(data).hexdigest()


def git(*args):
    return subprocess.check_output(['git','-C',str(ROOT),*args]).decode().strip()


class Inputs:
    def __init__(self, out):
        self.path=out/'input-cache.json'
        self.old=json.loads(self.path.read_text()) if self.path.exists() else {}
        self.entries={}
    def hash(self, path):
        path=path.resolve();s=path.stat();key=str(path)
        stamp=[s.st_size,s.st_mtime_ns,s.st_ctime_ns]
        old=self.old.get(key,{})
        if old.get('stamp')==stamp:
            h=old['sha256']
        else:
            h=hashlib.sha256()
            with path.open('rb') as f:
                for block in iter(lambda:f.read(1<<20),b''):h.update(block)
            h=h.hexdigest()
        self.entries[key]={'stamp':stamp,'sha256':h}
        return {'path':key,'bytes':s.st_size,'sha256':h}
    def save(self):self.path.write_text(dump(self.entries))


def build(out, inputs):
    source=ROOT/'multiplayer/mhnet'
    cpp=sorted((source/'src').glob('*.cpp'))
    files=cpp+sorted((source/'include/mhnet').glob('*.hpp'))+list(Path(__file__).parent.glob('*.cpp'))
    files+= [source/'tests/hall_codec_tests.cpp',source/'tests/test_support.hpp',source/'CMakeLists.txt']
    compiler=os.environ.get('CXX','c++')
    version=subprocess.check_output([compiler,'--version']).decode().splitlines()[0]
    key=digest(dump({'compiler':version,'flags':['-std=c++17','-O1','-pthread'],'files':[inputs.hash(f) for f in files]}).encode())
    bindir=out/'build'/key;bindir.mkdir(parents=True,exist_ok=True)
    env=dict(os.environ, TMPDIR=str(out/'tmp'))
    (out/'tmp').mkdir(exist_ok=True)
    if not all((bindir/n).exists() for n in ['replay','fixtures']):
        commands=[['cmake','-S',str(source),'-B',str(bindir/'core'),'-DBUILD_TESTING=OFF','-DCMAKE_CXX_COMPILER='+compiler],['cmake','--build',str(bindir/'core'),'--target','mhnet','-j','4']]
        with (out/'core-build.log').open('w') as log:
            for cmd in commands:subprocess.run(cmd,check=True,stdout=log,stderr=log,env=env)
    for name in ['replay','fixtures']:
        dest=bindir/name
        if not dest.exists():
            command=[compiler,'-std=c++17','-O1','-pthread','-I'+str(source/'include'),str(Path(__file__).parent/(name+'.cpp')),str(bindir/'core/libmhnet.a'),'-o',str(dest)]
            result=subprocess.run(command,capture_output=True,text=True,env=env)
            (out/(name+'-build.log')).write_text(result.stdout+result.stderr)
            if result.returncode:raise RuntimeError('build failed: '+str(out/(name+'-build.log')))
    return bindir, {'compiler':version,'source_fingerprint':key}


def structure(data, direction):
    """Boundary census only. Semantic validation is exclusively the actual codec."""
    header=20 if direction=='psp_to_native' else 30
    rows=[];off=4
    while off<len(data):
        if len(data)-off<header:return rows, 'truncated_header'
        r=data[off:];body=int.from_bytes(r[4:6],'big');end=off+header+body
        item={'offset':off,'family':r[0],'kind':r[1],'id':f'0x{int.from_bytes(r[2:4],"big"):04x}',
              'body_bytes':body,'status':int.from_bytes(r[8:10],'big'),'repeat':r[header-4], 'subtype':None}
        if end>len(data):rows.append(item);return rows,'truncated_body'
        b=data[off+header:end]
        if item['id'] in ['0x6402','0x6404'] and len(b)>=2:
            x=2+int.from_bytes(b[:2],'big')
            if x+6<=len(b):item['subtype']=int.from_bytes(b[x+2:x+6],'little')
        rows.append(item);off=end
    return rows, 'complete' if rows else 'empty'


def classify(status, policy, eligible):
    if status=='ok':return 'verified_translation' if policy=='ok' and eligible else 'policy_rejection'
    if status in ['unsupported_schema','unsupported_opcode','unsupported_profile']:return 'unsupported'
    if status in ['malformed_record','truncated','too_large','invalid_length','empty_datagram']:return 'malformed'
    return 'context_rejection'


def discover(root, out):
    found=[]
    for base, dirs, files in os.walk(root):
        if (Path(base)/'.mpa-output').exists():dirs[:]=[];continue
        dirs[:]=sorted(d for d in dirs if d not in ['build','asan','tsan','tmp','host-artifacts','settings','settings-native','ghidra-settings','ghidra','ghidra-project','project'] and not d.startswith(('mhnet-native-test-','validation-')) and (Path(base)/d).resolve()!=out)
        for f in sorted(files):
            if f in ['corpus.json','decoded.json','acquisition.json'] or (f.endswith('.cap') and f.startswith('mhnet-lobby-')):found.append(Path(base)/f)
    return sorted(found)


def load_corpus(path):
    packets=[];issues=[]
    if path.name=='acquisition.json':
        obj=json.loads(path.read_text())
        if obj.get('format')!='mhnet-acquisition-v1' or obj.get('profile',{}).get('product')!='ULUS10391':return [],[{'error':'invalid_acquisition_format'}]
        for i,r in enumerate(obj['records']):
            data=bytes.fromhex(r['payload_hex'])
            if digest(data)!=r['sha256'] or r['api_result']!=0 or r['port']!=10000 or r.get('direction') not in ['send','receive'] or not context_tools.valid_mac(r.get('local_mac')) or not (context_tools.valid_mac(r.get('peer_mac')) or (r['direction']=='send' and r.get('peer_mac')=='ffffffffffff')):issues.append({'record':i,'error':'invalid_acquisition_record'});continue
            packets.append({'data':data,'direction':'psp_to_native','evidence':{'path':str(path),'packet_index':i,'api_direction':r['direction']},'expected':None,'context':None})
        return packets,issues
    if path.suffix=='.cap':
        b=path.read_bytes();off=16
        if b[:16]!=b'MHNLCAP1'+bytes([1,0,0,0,0,0,0,0]):return [],[{'error':'invalid_capture_header'}]
        while off<len(b):
            if len(b)-off<40:issues.append({'offset':off,'error':'partial_capture_header'});break
            n=struct.unpack_from('<I',b,off)[0];ns,ps=struct.unpack_from('<II',b,off+32)
            if n!=40+ns+ps or n<40 or n>16424 or off+n>len(b):issues.append({'offset':off,'error':'partial_or_invalid_capture_record'});break
            native=b[off+40:off+40+ns];expected=b[off+40+ns:off+n]
            packets.append({'data':native,'direction':'native_to_psp','evidence':{'path':str(path),'byte_offset':off+40},'expected':expected if expected else None,'capture_status':b[off+31],'context':None})
            off+=n
        return packets,issues
    obj=json.loads(path.read_text())
    if path.name=='corpus.json' and obj.get('format')!='mhnet-pdp-corpus-v1':return [],[{'error':'unrecognized_corpus_format'}]
    for i,r in enumerate(obj.get('packets',[])):
        meta=r.get('metadata',{});raw=meta.get('raw_hex') if path.name=='corpus.json' else r.get('hex')
        if raw is None:continue
        if path.name=='corpus.json' and (meta.get('raw_complete')!='1' or meta.get('os_truncated')!='0'):
            issues.append({'record':i,'error':'incomplete_corpus_packet'});continue
        if path.name=='decoded.json' and (r.get('kind')!='udp' or r.get('sport')!=10000 or r.get('dport')!=10000):continue
        try:data=bytes.fromhex(raw)
        except ValueError:issues.append({'record':i,'error':'invalid_hex'});continue
        if path.name=='corpus.json' and int(meta.get('datagram_length',-1))!=len(data):issues.append({'record':i,'error':'recorded_length_mismatch'});continue
        if r.get('sha256') and digest(data)!=r['sha256']:issues.append({'record':i,'error':'packet_hash_mismatch'});continue
        if r.get('file'):
            sibling=path.parent/r['file']
            if not sibling.is_file() or sibling.read_bytes()!=data:issues.append({'record':i,'error':'packet_file_mismatch'});continue
        context=None  # MPA.2: no synthetic membership for captured traffic.
        packets.append({'data':data,'direction':'psp_to_native','evidence':{'path':str(path),'packet_index':i,'source_line':r.get('source_line')},'context':context,'expected':None})
    return packets,issues


def replay(executable, packets, statuses):
    requests=[];indices=[]
    for i,p in enumerate(packets):
        c=p['context']
        inspect=c is None
        if inspect:c={'local':'024d48000001','source':'024d48000002','peers':[],'outer':'ffffffffffff'}
        for field in ['local','source','outer']:
            if not re.fullmatch('[0-9a-f]{12}',c[field]):raise ValueError('invalid context '+field)
        if not all(re.fullmatch('[0-9a-f]{12}',x) for x in c['peers']):raise ValueError('invalid context peers')
        indices.append(i);requests.append(' '.join([('inspect_' if inspect else '')+p['direction'],c['local'],c['source'],','.join(c['peers']) or '-',c['outer'],p['data'].hex() or '-']))
    result=subprocess.run([str(executable)],input='\n'.join(requests)+'\n' if requests else '',text=True,capture_output=True,check=True)
    lines=result.stdout.splitlines()
    if len(lines)!=len(indices):raise ValueError('replay result count mismatch')
    for i,line in zip(indices,lines):
        status,offset,count,policy,eligible,raw=line.split();p=packets[i]
        p['result']={'status':statuses[int(status)],'offset':int(offset),'records':int(count),'policy_status':statuses[int(policy)],'eligible':eligible=='1'}
        p['result']['scope']='translation' if p['context'] else 'header_layout_only'
        p['category']=classify(p['result']['status'],p['result']['policy_status'],eligible=='1')
        if p['context'] is None and p['result']['status']=='ok':p['category']='unreplayed_missing_context'
        if p['context'] is None:p['result']['policy_status']=None;p['result']['eligible']=None
        if p['context'] is not None and p.get('expected') is not None:
            p['golden_match']=bytes.fromhex(raw) == p['expected'] if raw!='-' else False
            if p['result']['status']=='ok' and not p['golden_match']:p['category']='golden_mismatch'
    for p in packets:
        if 'category' not in p:p['category']='unreplayed_missing_context'


def markdown_tables(path):
    rows=[]
    for line,text in enumerate(path.read_text().splitlines(),1):
        if text.startswith('|') and not re.fullmatch(r'[| :\-]+',text):rows.append({'line':line,'cells':text.strip('|').split('|')})
    return {'path':str(path),'rows':rows}


def run(args):
    if subprocess.run(['git','-C',str(ROOT),'merge-base','--is-ancestor',BASELINE,'HEAD'],capture_output=True).returncode:raise ValueError('verified checkpoint is not an ancestor')
    out=args.output.resolve()
    if out==LOCAL.resolve() or not out.is_relative_to(LOCAL.resolve()):raise ValueError('output must be under multiplayer/local/')
    out.mkdir(parents=True,exist_ok=True)
    if any(out.iterdir()) and not (out/'.mpa-output').exists() and not (out/'input-cache.json').exists():raise ValueError('nonempty output directory is not an MPA output')
    (out/'.mpa-output').write_text('mhnet-mpa-v1\n')
    inputs=Inputs(out);inputs.hash(Path(__file__));inputs.hash(Path(context_tools.__file__))
    bindir,toolchain=build(out,inputs)
    type_text=(ROOT/'multiplayer/mhnet/include/mhnet/types.hpp').read_text()
    enum=type_text.split('enum class Status')[1].split('{',1)[1].split('}',1)[0]
    statuses=re.findall(r'^\s*([a-z_]+)\s*,',re.sub(r'//[^\n]*','',enum),re.M)
    matrix=json.loads(MATRIX.read_text());inputs.hash(MATRIX)
    cpp=ROOT/'multiplayer/mhnet/src/lobby_codec.cpp';code=cpp.read_text();inputs.hash(cpp)
    source_refs=[ROOT/'multiplayer/docs'/n for n in ['STAGE4B_LOBBY_SCHEMAS.md','STAGE4D1_QUEST_ADVERTISEMENT_JOINING.md','STAGE4D1_1_QUEST_DETAILS_CONFIRMATION.md','STAGE4D1_2_HUNTER_QUEST_STATE.md']]
    tables=[]
    for path in sorted([*DOCS.glob('*.md'),ROOT/'multiplayer/docs/COMPATIBILITY_MATRIX.md',ROOT/'multiplayer/docs/PROTOCOL_COMPARISON.md']):
        inputs.hash(path);tables.append(markdown_tables(path))
    for path in source_refs:inputs.hash(path)
    for path in [LOCAL/'stage3d/lobby-psp-receivers.json',LOCAL/'stage3d/lobby-native-receivers.json',LOCAL/'stage4d1/native-room.txt',LOCAL/'stage4d1/psp-fields.txt',LOCAL/'stage4b46/ram_08804000_09b23c80.bin',LOCAL/'psp/EBOOT.ELF',LOCAL/'ios/MH Unite',Path('/Users/kolynlin/Files/MHFU/DATA.BIN')]:
        if path.is_file():inputs.hash(path)
    exports=collections.defaultdict(list)
    for path in [LOCAL/'stage3d/lobby-psp.txt',LOCAL/'stage3d/lobby-native.txt',LOCAL/'stage4d1/native-room.txt',LOCAL/'stage4d1/psp-room.txt',LOCAL/'stage4d1/state-sync-1/psp-fields.txt']:
        if not path.is_file():continue
        inputs.hash(path)
        for i,line in enumerate(path.read_text().splitlines(),1):
            match=re.match(r'=== (?:0x)?([0-9a-fA-F]+) ',line)
            if match:exports[int(match[1],16)].append({'path':str(path.relative_to(ROOT)),'line':i})
    packets=[];corpora=[];context_records=[];context_issues=[]
    context_cache_path=out/'context-cache.json';context_cache=json.loads(context_cache_path.read_text()) if context_cache_path.exists() else {}
    contexts=json.loads(args.contexts.read_text()) if args.contexts else None
    if contexts:context_tools.validate_manifest(contexts)
    if args.contexts:inputs.hash(args.contexts)
    for path in discover(LOCAL,out):
        provenance=inputs.hash(path)
        parsed,issues=load_corpus(path)
        if path.name=='corpus.json':
            for f in sorted(path.parent.glob('packet-*.bin')):inputs.hash(f)
        dependencies=[LOCAL/'archive/host-logs/mhnet-pdp-capture.txt'] if path.name=='corpus.json' else ([path.parent/'PROVENANCE.json',LOCAL/'archive/packet-captures/mhfu-two-player.pcap'] if path.name=='decoded.json' else [])
        recovery_key=digest(dump({'corpus':provenance,'accepted_packet_hashes':[digest(p['data']) for p in parsed],'recoverer':inputs.hash(Path(context_tools.__file__)),'dependencies':[inputs.hash(f) if f.exists() else {'missing':str(f)} for f in dependencies]}).encode())
        if recovery_key not in context_cache:context_cache[recovery_key]=context_tools.recover(path,parsed,LOCAL)
        recovered,issues_context=context_cache[recovery_key]
        context_issues.extend(issues_context)
        for p,r in zip(parsed,recovered):
            p['context_recovery']=r;p['context']=r['context'] if r['state']=='recovered' else None
            for e in r.get('evidence',[]):inputs.hash(Path(e['path']))
        if contexts:context_tools.apply_manifest(contexts,str(path),parsed,inputs)
        context_records.extend(p['context_recovery'] for p in parsed)
        packets+=parsed;corpora.append(dict(provenance,packets=len(parsed),issues=issues,original_sources=json.loads(path.read_text()).get('sources',[]) if path.name=='corpus.json' else [],original_sources_verified=False))
    context_cache_path.write_text(dump(context_cache))
    fixture_lines=subprocess.check_output([str(bindir/'fixtures')],text=True).splitlines()
    fixtures=[]
    for line in fixture_lines:
        name,direction,raw,golden=line.split()
        fixtures.append({'data':bytes.fromhex(raw),'expected':bytes.fromhex(golden),'direction':direction,'context':{'local':'024d48000001','source':'024d48000002','peers':['024d48000002','024d48000003'],'outer':'ffffffffffff','provenance':'existing hall_codec_tests.cpp builders'},'evidence':{'path':'multiplayer/mhnet/tests/hall_codec_tests.cpp','fixture':name}})
    references=[];reference_manifest=None
    if getattr(args,"reference_corpus",None):
        references,reference_manifest=reference_tools.load(args.reference_corpus)
        inputs.hash(args.reference_corpus);inputs.hash(Path(reference_tools.__file__))
    all_packets=packets+fixtures+references
    # Cache actual-codec results by bytes + exact registry/direction + source fingerprint.
    cache_path=out/'replay-cache.json';cache=json.loads(cache_path.read_text()) if cache_path.exists() else {};pending=[]
    for p in all_packets:
        p['cache_key']=digest(dump({'bytes':p['data'].hex(),'direction':p['direction'],'context':p['context'],'golden':p['expected'].hex() if p['expected'] is not None else None,'codec':toolchain['source_fingerprint'],'analysis':digest(Path(__file__).read_bytes()+Path(context_tools.__file__).read_bytes())}).encode())
        if p['cache_key'] in cache:p.update(cache[p['cache_key']])
        else:pending.append(p)
    replay(bindir/'replay',pending,statuses)
    for p in pending:cache[p['cache_key']]={k:p[k] for k in ['result','category','golden_match'] if k in p}
    cache_path.write_text(dump(cache))
    observed=collections.defaultdict(list);entries=[];groups={}
    for p in all_packets:
        rows,boundary=structure(p['data'],p['direction'])
        item={'sha256':digest(p['data']),'bytes':len(p['data']),'direction':p['direction'],'boundary':boundary,'records':rows,'evidence':p['evidence'],'context':p['context'],'category':p['category'],'result':p.get('result'),'golden_match':p.get('golden_match'),'historical_capture_status':p.get('capture_status'),'context_recovery':p.get('context_recovery',{'state':'synthetic_fixture'})}
        entries.append(item)
        signature={'direction':item['direction'],'category':item['category'],'boundary':boundary,'records':[{k:r[k] for k in ['family','kind','id','subtype','body_bytes','status','repeat']} for r in rows],'result':item['result']}
        key=digest(dump(signature).encode());group=groups.setdefault(key,dict(signature,count=0,evidence=[]));group['count']+=1;group['evidence'].append(p['evidence'])
        for row in rows:observed[(row['family'],row['id'],row['kind'])].append(dict(row,direction=p['direction'],evidence=p['evidence']))
    atlas=[]
    for row in matrix:
        signature=(row['family'],row['key'],row['kind']);obs=observed[signature]
        refs=[{'path':str(cpp.relative_to(ROOT)),'line':i,'text':line.strip()} for i,line in enumerate(code.splitlines(),1) if row['key'] in line.lower()]
        current=[{'path':str(path.relative_to(ROOT)),'line':i,'text':line} for path in source_refs for i,line in enumerate(path.read_text().splitlines(),1) if row['key'][2:] in line.lower()]
        atlas.append({'matrix_index':row['index'],'family':row['family'],'id':row['key'],'kind':row['kind'],'subtypes_observed':sorted({o['subtype'] for o in obs if o['subtype'] is not None}),'legacy_matrix':row,
          'cached_exports':{a:exports[int(a,16)] for field in ['psp_constructors','native_constructors','psp_receiver','native_receiver'] for a in (row[field] if isinstance(row[field],list) else [row[field]]) if a and int(a,16) in exports},'producer_consumer':{k:row.get(k) for k in ['psp_constructors','native_constructors','psp_receiver','native_receiver']},'header_bytes':{'psp':20,'native':30,'sequence_prefix':4},
          'legacy_body_layout':row['body'],'current_codec_declarations':refs,'current_documented_findings':current,
          'observed_variants':sorted({(o['direction'],o['body_bytes'],o['status'],o['repeat'],o['subtype']) for o in obs},key=str),
          'routing_and_state':{'matrix_repeat':row['repeat'],'evidence':current,'runtime_authorization':'not simulated'},
          'codec_support':{'key_references_found':bool(refs),'replay_results':[{'category':e['category'],'scope':e['result']['scope'] if e['result'] else None,'evidence':e['evidence']} for e in entries if any((r['family'],r['id'],r['kind'])==signature for r in e['records'])],'warning':'key alone does not establish supported body/subtype'},
          'confidence':'cached static evidence; legacy claims may be superseded by current documented findings',
          'unresolved':['unobserved variants and branch/state conditions are not inferred','legacy matrix body is not a current production allowlist'],
          'evidence':{'path':str(MATRIX.relative_to(ROOT)),'json_pointer':'/'+str(row['index'])}})
    assert len(atlas)==len(matrix) and len({r['matrix_index'] for r in atlas})==len(matrix)
    fixture_results=entries[len(packets):len(packets)+len(fixtures)]
    if not all(e['golden_match'] and e['category']=='verified_translation' for e in fixture_results):raise ValueError('existing supported fixture mismatch')
    report={'format':'mhnet-mpa-replay-v1','scope':'offline codec/policy only; synthetic/explicit membership is not runtime authorization','corpora':corpora,'summary':dict.fromkeys(['verified_translation','unsupported','malformed','policy_rejection','context_rejection','unreplayed_missing_context','golden_mismatch'],0)|dict(collections.Counter(e['category'] for e in entries)), 'records':entries,'structural_groups':[groups[k] for k in sorted(groups)],'coverage':{'matrix_rows':len(atlas),'observed_matrix_rows':sum(bool(observed[(r['family'],r['key'],r['kind'])]) for r in matrix),'captured_matrix_rows':sum(any((x['family'],x['id'],x['kind'])==(r['family'],r['key'],r['kind']) for e in entries[:len(packets)] for x in e['records']) for r in matrix),'unobserved_matrix_indices':[r['index'] for r in matrix if not observed[(r['family'],r['key'],r['kind'])]],'captured_packets':len(packets),'golden_fixture_cases':len(fixtures),'matrix_observation_scope':'captures plus synthetic fixtures; not physical acceptance','fixture_cases':len(fixtures)},'limitations':['no stream/gameplay codecs or transport lifetime simulation','native captures without explicit context classified but not replayed','decoded PSP captures lack MAC membership context','no opaque payload acceptance or new support','no native iOS runtime/physical acceptance claim']}
    captured=entries[:len(packets)];synthetic=entries[len(packets):len(packets)+len(fixtures)];reference_entries=entries[len(packets)+len(fixtures):]
    counts=lambda values:dict.fromkeys(report['summary'],0)|dict(collections.Counter(e['category'] for e in values))
    unique={ (p['direction'],p['sha256']) for p in captured }
    context_counts=dict.fromkeys(['recovered','ambiguous','unavailable'],0)|dict(collections.Counter(e['context_recovery']['state'] for e in captured))
    report['format']='mhnet-mpa-replay-v2'
    report['reconciliation']={'captured_observations':len(captured),'unique_captured_packets':len(unique),'duplicate_captured_observations':len(captured)-len(unique),'synthetic_fixture_cases':len(synthetic),'executable_reference_cases':len(reference_entries),'executable_reference_categories':counts(reference_entries),'captured_categories':counts(captured),'fixture_categories':counts(synthetic),'context_states':context_counts,'semantic_replay_attempts':sum(e['result']['scope']=='translation' for e in captured),'all_observations':len(entries),'unresolved_structural_signatures':sum(g['category']!='verified_translation' for g in report['structural_groups'])}
    assert sum(counts(captured).values())==sum(context_counts.values())==len(captured)
    assert sum(report['summary'].values())==len(entries)==len(captured)+len(synthetic)+len(reference_entries)
    if reference_manifest is not None:
        report['executable_references']={'manifest':str(args.reference_corpus.resolve()),'primitive_cases':len(reference_manifest['records']),'replayed_envelopes':len(reference_entries),'unwrapped_primitives':len(reference_manifest['records'])-len(reference_entries),'scope':'synthetic envelopes containing executed primitives; not physically captured packets','physical_capture':False}
    baseline_path=LOCAL/'mpa1/replay.json'
    if baseline_path.is_file():
        baseline=json.loads(baseline_path.read_text());old=[e for e in baseline['records'] if 'fixture' not in e['evidence']]
        same=collections.Counter((e['direction'],e['sha256']) for e in old)==collections.Counter((e['direction'],e['sha256']) for e in captured)
        report['before_after']={'baseline':inputs.hash(baseline_path),'same_captured_multiset':same,'before':{'captured_observations':len(old),'semantic_replay_attempts':sum(e['result']['scope']=='translation' for e in old),'successful_translations':sum(e['category']=='verified_translation' for e in old),'context_caveat':'MPA.1 captured semantic replay used explicitly synthetic incomplete registry; not recovered historical context'},'after':{'captured_observations':len(captured),'recovered_contexts':context_counts.get('recovered',0),'semantic_replay_attempts':report['reconciliation']['semantic_replay_attempts'],'successful_translations':report['reconciliation']['captured_categories'].get('verified_translation',0)}}
    report['reconciliation']['identity_rejections']=sum(e['result']['status'] in ['invalid_mac','invalid_alias','local_identity','identity_conflict','mac_collision','missing_membership','retiring_identity','stale_generation'] for e in captured)
    report['reconciliation']['failure_scopes']=dict(collections.Counter(e['result']['scope'] for e in captured if e['category'] not in ['verified_translation','unreplayed_missing_context']))
    manifest={'format':'mhnet-context-v1','records':context_records,'recovery_issues':context_issues,'unbound_evidence':[dict(inputs.hash(path),context_state='unavailable',reason='no exact session/PID/epoch linkage to the native corpus; configuration or another session cannot establish this membership') for path in sorted([*LOCAL.glob('archive/configurations/mhnet.json'),*LOCAL.glob('archive/native-diagnostics/*fidelity*.bin'),*LOCAL.glob('stage4d1/state-sync-1/*fidelity*.bin')])],'limitations':['PRO membership snapshots do not recreate native receive-lifetime permits','unbound configuration/fidelity evidence cannot establish historical membership']}
    context_tools.validate_manifest(manifest)
    (out/'contexts.json').write_text(dump(manifest))
    (out/'atlas.json').write_text(dump({'format':'mhnet-mpa-atlas-v1','structural_primitives':{'evidence':'multiplayer/docs/STAGE4B_LOBBY_SCHEMAS.md and STAGE4D1_QUEST_ADVERTISEMENT_JOINING.md','identity':{'psp_mac_bytes':6,'native_alias_bytes':16,'I_payload_bytes':{'psp':8,'native':16},'mapping':'current PeerRegistry; PSP I residue canonicalized'},'B':{'psp_bytes':160,'native_bytes':186,'game_bytes_copied':121,'room_byte_offsets':{'psp':147,'native':163},'room_identity_offsets':{'psp':152,'native':168},'unknown_gap':'zero-only; see current codec for exceptions'},'X':{'psp_header_bytes':12,'native_header_bytes':20,'warning':'only verified subtype payloads supported'},'authorization':'codec success does not authorize delivery or transport'},'lobby_rows':atlas,'supplemental_protocol_tables':tables}))
    (out/'replay.json').write_text(dump(report))
    provenance={'checkpoint':git('rev-parse',BASELINE),'head':git('rev-parse','HEAD'),'toolchain':toolchain,'inputs':[{'path':p,'sha256':v['sha256']} for p,v in sorted(inputs.entries.items())],'external_code_imported':False,'reference_repositories':{str(path):subprocess.check_output(['git','-C',str(path),'rev-parse','HEAD'],text=True).strip() for path in [ROOT.parent/'modkit',ROOT.parent/'FreedomUniteRecomp'] if (path/'.git').exists()}}
    (out/'provenance.json').write_text(dump(provenance));inputs.save()
    (out/'SUMMARY.md').write_text('# MPA.2 offline report\n\n'+f'{len(atlas)} lobby rows accounted for; {report["coverage"]["observed_matrix_rows"]} observed.\n\n'+dump(report['reconciliation'])+'\nSee replay.json for exact evidence and structural groups. Physical acceptance remains pending.\n')
    print(dump({'output':str(out),'coverage':report['coverage'],'summary':report['summary']}))


def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--output',type=Path,default=LOCAL/'mpa2');parser.add_argument('--contexts',type=Path);parser.add_argument('--reference-corpus',type=Path);args=parser.parse_args()
    run(args)
if __name__=='__main__':main()
