#!/usr/bin/env python3
"""Generate distribution deltas from private, pinned executable inputs; never export executables.
Does not build IPAs or execute guest code. Runtime must be the separately compiled release dylib.
"""
import argparse, hashlib, json, sys, zipfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from mhfu_patch import engine, manifest, macho
ROOT=Path(__file__).resolve().parents[1]
RUNTIME_SHA='2932e9eed64970be6a43d4c2bac355cee4b86361826ef4c2b864b86265a59037'
R8_IPAD_SHA='33ef53b0348ceb295cc82bc2a89d9de962b23a1e38beab321f9dc3ac501918d6'
R8_TARGETS={'ipad-air-m2':R8_IPAD_SHA,'iphone12-14':'1b1de4f3de1c040110277c1e1eee21ed3111160171380bacbcd4b55488a7f044'}
CHAT_R8_IPAD_SHA='379ffad6fa49a97552bdfb1cda28da6404074ae23c44a63d065d4615dc5ba6e1'
TARGETS={'ipad-air-m2':'25b49af0a1d88a699763e9ae3d7edb7eb0378454feaadd698957d36039b88f4d',
         'iphone12-14':'e21c20852fe8f06254ce5d5d0ce7c167c7e2ddec16ba65ce3d224e60b7c123f0'}
def sha(b):return hashlib.sha256(b).hexdigest()
def executable(path):
    with zipfile.ZipFile(path) as z:
        names=[n for n in z.namelist() if n.startswith('Payload/') and n.endswith('.app/MH Unite')]
        if len(names)!=1:raise ValueError('ambiguous executable')
        data=z.read(names[0])
    return macho.extract(data,macho.find_arm64(macho.analyze(data)))
def add_ipad_chat(target):
    """Carry guarded UI deltas onto the historical r8 target without MHNet changes."""
    from tools import build_ipad_patch as ui
    if sha(target)!=R8_IPAD_SHA:raise ValueError('unexpected pre-chat r8 executable')
    helper=ui.assemble(ui.ASM_DIR/'ui_layout_hook.s')
    steps=[ui.make_step('chat.dispatch',ui.UI_LAYOUT_CAVE+0x68,
                        bytes.fromhex('a1ffff54'),helper[0x68:0x6c]),
           ui.make_step('chat.extension',ui.UI_CHAT_CAVE,bytes(ui.UI_CHAT_SIZE),
                        helper[ui.UI_CHAT_OFFSET:ui.UI_CHAT_OFFSET+ui.UI_CHAT_SIZE]),
           ui.make_step('shell.extension',ui.UI_SHELL_CAVE,bytes(ui.UI_SHELL_SIZE),helper[ui.UI_SHELL_OFFSET:])]
    result=ui.apply_steps(target,steps)
    if sha(result)!=CHAT_R8_IPAD_SHA:raise ValueError('unexpected chat/r8 executable result')
    return ui.build_focus_patch(result)[0]
def generate(args):
    raw=(ROOT/'patches/mhfu-ios.json').read_bytes(); m=json.loads(raw);source=executable(args.source_ipa)
    if sha(source) not in m['slice']['source_sha256']:raise ValueError('unrecognized original executable')
    from multiplayer.native.mhnet.prepare_hall_full import patch as presentation
    from multiplayer.native.mhnet.hunter.prepare_error_observer import patch as observer
    ipad_base=executable(args.ipad_ipa)
    if sha(ipad_base)!=TARGETS['ipad-air-m2']:raise ValueError('unexpected reference iPad base')
    prepared,_=presentation(ipad_base)
    prepared,observation=observer(prepared,args.work_dir, args.work_dir/'error_hook_layout.hpp',lifetime=True)
    if sha(prepared)!=R8_IPAD_SHA:raise ValueError('r8 executable recipe differs from reviewed package')
    common_changes=[(i,a,b) for i,(a,b) in enumerate(zip(ipad_base,prepared)) if a!=b]
    out=ROOT/'patches/mhnet';out.mkdir(exist_ok=True);profiles={}
    for ident,path in [('ipad-air-m2',args.ipad_ipa),('iphone12-14',args.iphone_ipa)]:
        target=executable(path)
        if sha(target)!=TARGETS[ident]:raise ValueError('unrecognized accepted MHNet executable: '+ident)
        ranges=[(0x3000,0xA0+observation['size'])]
        ranges += [(q['site']-0x100000000,4) for q in observation['sites']]
        ranges += [(a-0x100000000,4) for a in [0x1002324AC,0x100232F24,0x10042B89C,0x10023108C]]
        for offset,length in ranges:
            if target[offset:offset+length]!=ipad_base[offset:offset+length]:
                raise ValueError('r8 observation/presentation range differs on device: '+ident)
        patched=bytearray(target)
        for offset,expected,replacement in common_changes:
            if patched[offset]!=expected:raise ValueError('r8 patch conflicts with device compatibility bytes: '+ident+' '+hex(offset))
            patched[offset]=replacement
        target=bytes(patched)
        if sha(target)!=R8_TARGETS[ident]:raise ValueError('unexpected r8 device result: '+ident)
        if ident=='ipad-air-m2':target=add_ipad_chat(target)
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
            'runtime':'public-membership-diagnostic-8','known_mhnet_input_sha256':[*TARGETS.values(),CHAT_R8_IPAD_SHA],'provenance':'Pinned device bases plus verified r8 presentation/observer patches; current source runtime with missing-only provisioning. No game executable included.'}
    (out/'overlay.json').write_text(json.dumps(report,indent=2,sort_keys=True)+'\n')
    print(json.dumps({'profiles':list(profiles),'assets':assets},indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ['source-ipa','ipad-ipa','iphone-ipa','runtime']:p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--work-dir',type=Path,default=ROOT/'multiplayer/local/distribution/r8/observer')
    generate(p.parse_args())
