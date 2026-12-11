#!/usr/bin/env python3
"""Generate distribution deltas from private, pinned executable inputs; never export executables.
Does not build IPAs or execute guest code. Runtime must be the separately compiled release dylib.
"""
import argparse, hashlib, json, sys, zipfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from mhfu_patch import engine, manifest, macho
ROOT=Path(__file__).resolve().parents[1]
RUNTIME_SHA='f3d9e9d89496c56036d628d9bc46028be330314f5682178a4138e0d65436744c'
TARGETS={'ipad-air-m2':'25b49af0a1d88a699763e9ae3d7edb7eb0378454feaadd698957d36039b88f4d',
         'iphone12-14':'e21c20852fe8f06254ce5d5d0ce7c167c7e2ddec16ba65ce3d224e60b7c123f0'}
def sha(b):return hashlib.sha256(b).hexdigest()
def executable(path):
    with zipfile.ZipFile(path) as z:
        names=[n for n in z.namelist() if n.startswith('Payload/') and n.endswith('.app/MH Unite')]
        if len(names)!=1:raise ValueError('ambiguous executable')
        data=z.read(names[0])
    return macho.extract(data,macho.find_arm64(macho.analyze(data)))
def generate(args):
    raw=(ROOT/'patches/mhfu-ios.json').read_bytes(); m=json.loads(raw);source=executable(args.source_ipa)
    if sha(source) not in m['slice']['source_sha256']:raise ValueError('unrecognized original executable')
    out=ROOT/'patches/mhnet';out.mkdir(exist_ok=True);profiles={}
    for ident,path in [('ipad-air-m2',args.ipad_ipa),('iphone12-14',args.iphone_ipa)]:
        target=executable(path)
        if sha(target)!=TARGETS[ident]:raise ValueError('unrecognized accepted MHNet executable: '+ident)
        baseline,_,_=engine.apply_steps(source,m,profile=manifest.select_profile(m,ident))
        if sha(baseline)!=manifest.profile_result_sha(m,manifest.select_profile(m,ident)):raise ValueError('ordinary profile result mismatch')
        if len(baseline)!=len(target):raise ValueError('executable size changed')
        steps=[];i=0
        while i<len(target):
            if baseline[i]==target[i]:i+=1;continue
            start=i
            while i<len(target) and baseline[i]!=target[i]:i+=1
            steps.append({'id':'mhnet.'+str(len(steps)), 'feature':'mhnet','vaddr':hex(int(m['slice']['vaddr_base'],0)+start),'expect':baseline[start:i].hex(),'replace':target[start:i].hex()})
        profiles[ident]={'base_sha256':sha(baseline),'result_sha256':sha(target),'steps':steps}
    defaults={'mhnet.json':json.dumps({'schema':2,'halls':{'24000':'MHP2Q000'},'lobby_udp':'bidirectional','questnet':True},indent=2)+'\n',
              'servers.json':json.dumps({'schema':1,'selected':'official:socom.cc','custom':[]},indent=2)+'\n'}
    for name,text in defaults.items():(out/name).write_text(text)
    runtime=args.runtime.read_bytes()
    if sha(runtime)!=RUNTIME_SHA:raise ValueError('runtime differs from pinned distribution build; review and update release pin explicitly')
    (out/'libmhnet_native.dylib').write_bytes(runtime)
    (out/'mhnet-official-servers.json').write_bytes((ROOT/'multiplayer/native/mhnet/resources/mhnet-official-servers.json').read_bytes())
    assets={name:sha((out/name).read_bytes()) for name in [*defaults,'libmhnet_native.dylib','mhnet-official-servers.json']}
    report={'schema':1,'base_manifest_sha256':sha(raw),'original_slice_sha256':sha(source),'profiles':profiles,'assets':assets,
            'provenance':'Pinned accepted MHNet executable deltas; I8 r2 source runtime plus missing-only first-launch provisioning. No game executable included.'}
    (out/'overlay.json').write_text(json.dumps(report,indent=2,sort_keys=True)+'\n')
    print(json.dumps({'profiles':list(profiles),'assets':assets},indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ['source-ipa','ipad-ipa','iphone-ipa','runtime']:p.add_argument('--'+name,type=Path,required=True)
    generate(p.parse_args())
