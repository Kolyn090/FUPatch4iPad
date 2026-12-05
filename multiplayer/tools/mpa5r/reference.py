#!/usr/bin/env python3
"""Generate private executable PSP primitive reference fixtures using the calibrated probe."""
import argparse,collections,hashlib,importlib.util,json,subprocess,sys
from pathlib import Path
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parents[3]
OUT=ROOT/'multiplayer/local/mpa5r/references'
PROBE=OUT.parent/'probe'

def dump(v):return json.dumps(v,sort_keys=True,indent=2)+'\n'
def sha(p):return hashlib.sha256(Path(p).read_bytes()).hexdigest()
def write(p,b):p.write_bytes(b)
def load_replay():
    sys.path.insert(0,str(ROOT/'multiplayer/tools/mpa'))
    spec=importlib.util.spec_from_file_location('mpa_replay',ROOT/'multiplayer/tools/mpa/run.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m

def check_execution(d,guest,expected,cursor):
    if bytes.fromhex(d['output_hex'])!=expected or d['input_hex']!=guest.hex() or d['source_after_hex']!=guest.hex():raise ValueError('guest byte mismatch')
    if d['length']!=len(expected) or d['cursor_after']!=cursor+len(expected):raise ValueError('writer counters')
    if d['bad_accesses'] or d['dispatch_misses'] or not d['frame_restored']:raise ValueError('runtime failure')
    for reg in [0,16,17,18,19,20,21,22,23,28,29,30,31]:
        if d['registers_before'][reg]!=d['registers_after'][reg]:raise ValueError('register preservation')
    for c in d['memory_changes']:
        lo=c['address'];n=len(bytes.fromhex(c['after']))
        if len(bytes.fromhex(c['before']))!=n or not any(a<=lo and lo+n<=b for a,b in [(d['object'],d['object']+4),(d['object']+24+cursor,d['object']+24+cursor+len(expected)),(0x09FFF000-128,0x09FFF000)]):raise ValueError('unexpected memory change')

def envelope(packet,at,wire):
    data=bytearray(packet);data[at:at+len(wire)]=wire
    return {'hex':data.hex(),'primitive_offset':at,'construction':'existing quest_roster fixture; replace one same-size primitive only',
        'context':{'local':'024d48000001','source':'024d48000002','peers':['024d48000002','024d48000003'],'outer':'ffffffffffff','provenance':'controlled synthetic fixture registry'}}

def variants(base):
    # Explicit controlled fields, following the already verified primitive schemas.
    yield 'identity.peer2','identity',base['identity'],True
    yield 'identity.peer3','identity',bytes.fromhex('024d480000030000'),True
    yield 'identity.broadcast','identity',b'\xff'*6+b'\0\0',False
    yield 'identity.residue','identity',base['identity'][:6]+b'\xa5\x5a',True
    for name,text in [('baseline','AB'),('empty',''),('unicode','\u72e9\u4eba'),('nine_units','ABCDEFGHI')]:
        raw=text.encode('utf-16le');yield 'descriptor.'+name,'descriptor',raw.ljust(18,b'\0'),True
    yield 'minidata.baseline','minidata',base['minidata'],True
    # Hall -> posted -> joined -> cancellation with producer-owned room residue.
    for name,status,flag,room,owner in [('posted',3,1,4,2),('joined',3,0,4,2),('cancelled_residue',2,0,4,2),('hall',2,0,0,0)]:
        b=bytearray(base['minidata']);b[0x93]=room;b[0x98:0x9e]=bytes.fromhex(f'024d4800000{owner}') if owner else bytes(6);b[0x9e]=flag;b[0x9f]=status
        yield 'minidata.'+name,'minidata',bytes(b),True
    b=bytearray(base['minidata']);b[0x79:0x7c]=b'\x11\x22\x33';b[0x8c]=2
    yield 'minidata.caller_residue','minidata',bytes(b),True


def dependencies(out):
    idx=ROOT/'multiplayer/local/mpa3/psp-index.json';module=json.loads(idx.read_text())['modules'][0];cache=Path(module['index']);d=json.loads(cache.read_text())['result']
    calls=collections.defaultdict(list)
    for c in d['direct_calls']:calls[int(c['function'],16)].append(c)
    fs={int(f['start'],16):f for f in d['functions']}; matrix=json.loads((ROOT/'multiplayer/local/stage3d/lobby-matrix.json').read_text())
    roots=[('room_body',0x088B63A4),('hunter_minidata_resend',0x088B0C8C),('hunter_state_resend',0x0889D6EC),('central_X_producer',0x0889D8A8)]
    for r in matrix:
        if r['key'] in ['0x6603','0x6605']:
            roots.extend((r['key']+'/kind'+str(r['kind']),int(a,16)) for a in r['psp_constructors'])
    ir=json.loads((ROOT/'multiplayer/local/mpa4/normalized.json').read_text())['functions'];results=[]
    for name,root in roots:
        seen=set();q=[root]
        while q:
            f=q.pop()
            if f in seen:continue
            seen.add(f);q.extend(int(c['target'],16) for c in calls[f])
        norm=[f for f in ir if f.get('key',[None])[0]=='psp' and int(f['function'],16)==root]
        results.append({'name':name,'address':f'0x{root:08X}','cached_direct_closure_count':len(seen),'closure':[f'0x{x:08X}' for x in sorted(seen)],
            'missing_resident_ranges':[f'0x{x:08X}' for x in sorted(seen-set(fs))],
            'direct_calls':calls[root],'range':fs.get(root),'cached_normalization_evidence':[f['evidence'] for f in norm],
            'execution':'DEFERRED','reason':'direct calls do not establish globals, indirect calls, builder/session initialization or transport state; no invented guest state',
            'available_reference':'I/D/B primitive output only; quest-state B variations executed' })
    report={'format':'mhnet-mpa5r-dependencies-v1','source':{'path':str(cache),'sha256':sha(cache)},'scope':'cached direct-call reachability only; no new analysis or executable generation','candidates':results,'initialization_gates':{
        'room_body':{'required':'verified 0x088AFE78 builder singleton and initialized guest writer; no session stub replacement','evidence':str(ROOT/'multiplayer/local/stage4d1/psp-post.txt')+':2'},
        'roster':{'required':'builder singleton, membership count, 4 x 200-byte participant table at 0x09A294A4, eligibility and transaction/send state','evidence':str(ROOT/'multiplayer/local/stage3d/lobby-psp.txt')+':1407'},
        'hunter_state':{'required':'game-owned participant state and real sender transaction path; B-only object serialization is covered here','evidence':str(ROOT/'multiplayer/docs/STAGE4D1_2_HUNTER_QUEST_STATE.md')+':64'},
        'central_X':{'required':'resolve absent resident call target 0x09C279F0 and producer-owned state/dispatch dependencies; cannot assume overlay identity from address alone','evidence':str(cache)}}}
    (out/'dependencies.json').write_text(dump(report))

def captured_blocks():
    m=load_replay(); prior=json.loads((ROOT/'multiplayer/local/mpa2/replay.json').read_text());blocks=[]
    for corpus in prior['corpora']:
        path=Path(corpus['path']); source_sha=sha(path); packets,_=m.load_corpus(path)
        for p in packets:
            if p['direction']!='psp_to_native':continue
            rows,boundary=m.structure(p['data'],p['direction'])
            if boundary!='complete':continue
            for row in rows:
                if row['id']!='0x6101' or row['body_bytes']!=162:continue
                at=row['offset']+20;b=p['data'][at:at+162]
                if len(b)==162 and b[:2]==b'\0\xa0':
                    blocks.append({'output_hex':b.hex(),'evidence':p['evidence'],'offset':at,'corpus_sha256':source_sha})
    return blocks


def generate(refresh=False):
    OUT.mkdir(parents=True,exist_ok=True)
    calibration=OUT.parent/'execution.json';cal=json.loads(calibration.read_text())
    if cal['status']!='PASS' or cal['total_executions']!=27:raise ValueError('calibration missing')
    # Verify all recorded calibrated executable/source provenance without rerunning it.
    for p in cal['provenance']:
        if sha(p['path'])!=p['sha256']:raise ValueError('calibration provenance changed: '+p['path'])
    captures=captured_blocks()
    capture_sources={Path(e['evidence']['path']) for e in captures}
    files=[ROOT/'multiplayer/local/mpa4/normalized.json',ROOT/'multiplayer/local/stage3d/lobby-matrix.json',ROOT/'multiplayer/tools/mpa/run.py',ROOT/'multiplayer/tools/mpa/reference.py',*capture_sources,Path(__file__),PROBE,calibration,OUT.parent/'existing-fixtures.txt']+[Path(p['path']) for p in cal['provenance']]
    provenance=[{'path':str(p),'sha256':sha(p)} for p in sorted(set(files))]
    manifest=OUT/'reference-corpus.json'
    if manifest.exists() and not refresh:
        old=json.loads(manifest.read_text())
        if old['provenance']==provenance:
            m=load_replay();sys.path.insert(0,str(ROOT/'multiplayer/tools/mpa'));import reference as loader
            loader.load(manifest);print('Reused verified reference cache');return manifest
    line=next(l for l in (OUT.parent/'existing-fixtures.txt').read_text().splitlines() if l.startswith('quest_roster psp_to_native '));packet=bytes.fromhex(line.split()[2]);at=25;base={};offsets={}
    for name,n in [('identity',8),('descriptor',18),('minidata',160)]:
        if int.from_bytes(packet[at:at+2],'big')!=n:raise ValueError('fixture layout')
        offsets[name]=at;base[name]=packet[at+2:at+2+n];at+=2+n
    functions={'identity':0x088B0240,'descriptor':0x088B0284,'minidata':0x088B02C8};records=[]
    samples=list(variants(base)); capture_cases={}
    # At most eight unique complete wire B records; no transport context reconstruction.
    for b in sorted({e['output_hex'] for e in captures})[:8]:
        name='captured_B.'+hashlib.sha256(bytes.fromhex(b)).hexdigest()[:16]
        samples.append((name,'minidata',bytes.fromhex(b)[2:],False))
        capture_cases[name]=[e for e in captures if e['output_hex']==b]
    for i,(name,kind,payload,eligible) in enumerate(samples):
        width=len(payload);guest=payload if kind=='identity' else payload+width.to_bytes(2,'little');expected=width.to_bytes(2,'big')+payload
        inp=OUT/(name+'.input.bin');inp.write_bytes(guest);cursor,align=[(0,0),(7,1),(1,3)][i%3];runs=[]
        for _ in range(2):
            raw=subprocess.check_output([str(PROBE),hex(functions[kind]),str(inp),str(cursor),str(align)],timeout=5)
            check_execution(json.loads(raw),guest,expected,cursor);runs.append(raw)
        if runs[0]!=runs[1]:raise ValueError('nondeterministic guest execution')
        ev=OUT/(name+'.execution.json');ev.write_bytes(runs[0]);wire=bytes.fromhex(json.loads(runs[0])['output_hex'])
        records.append({'name':name,'input_origin':'reconstructed_object_from_captured_wire' if name in capture_cases else 'controlled_synthetic_object','capture_evidence':capture_cases.get(name,[]),'primitive':kind,'function':f'0x{functions[kind]:08X}','input_hex':guest.hex(),'output_hex':wire.hex(),'output_sha256':hashlib.sha256(wire).hexdigest(),
            'cursor':cursor,'source_alignment':align,'repeated_executions':2,'execution_evidence':ev.name,'execution_sha256':sha(ev),
            'existing_golden_match':payload==base[kind],
            'replay_envelope':envelope(packet,offsets[kind],wire) if eligible else None})
    report={'format':'mhnet-executable-reference-v1','origin':'controlled_guest_execution','physical_capture':False,'psprecomp_revision':cal['psprecomp_revision'],'provenance':provenance,
        'preserved_calibration':{'path':str(calibration),'sha256':sha(calibration),'executions':27,'rerun':False},
        'records':records,'counts':{'controlled_cases':len(records)-len(capture_cases),'capture_derived_cases':len(capture_cases),'reference_cases':len(records),'executions':len(records)*2,'replay_envelopes':sum(r['replay_envelope'] is not None for r in records)},
        'limitations':['controlled synthetic registry is not recovered transport context','same-size existing packet envelopes are synthetic; only marked primitive bytes are executed','serializer execution does not prove game-state transitions, membership settlement or multiplayer compatibility','original 27 calibration cases preserved, not counted as new captures']}
    manifest.write_text(dump(report));dependencies(OUT);return manifest


def compare_captures(manifest):
    report=json.loads(manifest.read_text());evidence=captured_blocks()
    comparisons=[]
    for r in report['records']:
        matches=[e for e in evidence if e['output_hex']==r['output_hex']]
        comparisons.append({'case':r['name'],'exact_captured_6101_B_matches':len(matches),'evidence':matches,
            'scope':'exact complete B bytes only; no transport, lifetime or game-state equivalence',
            'not_compared_reason':None if r['primitive']=='minidata' else 'bounded capture comparison supports direct 6101 B only'})
    (OUT/'capture-comparison.json').write_text(dump({'format':'mhnet-reference-capture-comparison-v1','captured_B_observations':len(evidence),'comparisons':comparisons}))


def main():
    p=argparse.ArgumentParser();p.add_argument('--refresh',action='store_true');p.add_argument('--replay',action='store_true');a=p.parse_args()
    manifest=generate(a.refresh);compare_captures(manifest)
    if a.replay:
        subprocess.run([sys.executable,str(ROOT/'multiplayer/tools/mpa/run.py'),'--reference-corpus',str(manifest)],check=True)
    print(manifest)
if __name__=='__main__':main()
