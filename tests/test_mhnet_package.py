"""Binary package trust boundary and real offline patcher integration."""
import copy
import io
import json
import os
from pathlib import Path
import plistlib
import struct
import tempfile
import unittest
from unittest.mock import patch
import zipfile
from mhfu_patch import mhnet_package as bp, engine, manifest
ROOT = Path(__file__).resolve().parents[1]
RAW = (ROOT/'patches/mhfu-ios.json').read_bytes()

def archive(payload):
    b = io.BytesIO()
    with zipfile.ZipFile(b,'w') as z:
        for name,data in sorted(payload.items()): z.writestr(name,data)
    return b.getvalue()

def fixture(version='0.0.1-test'):
    ordinary=json.loads(RAW)
    name=b'@executable_path/Frameworks/libmhnet_native.dylib\0'
    length=(24+len(name)+7)//8*8
    runtime=struct.pack('<8I',0xfeedfacf,0x100000c,0,6,2,length+24,0,0)
    runtime+=struct.pack('<6I',0xd,length,24,0,0,0)+name+b'\0'*(length-24-len(name))
    runtime+=struct.pack('<6I',0x32,24,2,12<<16,0,0)
    payload={x:b'notice' for x in bp.PAYLOADS}
    payload.update({'runtime/libmhnet_native.dylib':runtime,'config/mhnet.json':b'{"schema":2,"halls":{"24000":"MHP2Q000"},"lobby_udp":"bidirectional","questnet":true}', 'config/servers.json':b'{"schema":1,"selected":"official:socom.cc","custom":[]}','config/mhnet-official-servers.json':b'{}'})
    overlay={'schema':1,'base_manifest_sha256':bp.sha(RAW),'assets':{Path(x).name:bp.sha(payload[x]) for x in bp.ASSETS},'known_mhnet_input_sha256':[], 'profiles':{}}
    for p in ordinary['profiles']:
        if p['id'] in ('ipad-air-m2','iphone12-14'):
            overlay['profiles'][p['id']]={'base_sha256':p['result_sha256'],'result_sha256':'a'*64,'steps':[{'id':'mhnet.'+p['id'],'feature':'mhnet','vaddr':'0x100000100','expect':'00','replace':'01'}]}
    payload['patches/overlay.json']=bp.canonical(overlay)
    meta={'format':bp.FORMAT,'schema':1,'patcher_api':1,'package_version':version,'runtime_abi':bp.ABI,'base_manifest_sha256':bp.sha(RAW),'ordinary_profiles':{p['id']:p['result_sha256'] for p in ordinary['profiles']},'runtime_target':bp.runtime_info(runtime),'files':{n:{'size':len(d),'sha256':bp.sha(d)} for n,d in payload.items()},'release':{'public_distribution_approved':False,'license_review':'required'}}
    payload['package.json']=bp.canonical(meta)
    return payload

class PackageTests(unittest.TestCase):
    def setUp(self):
        self.payload=fixture()
        mock=patch.object(bp,'OFFICIAL_SERVERS_SHA256',bp.sha(b'{}'));mock.start();self.addCleanup(mock.stop)
    def read(self,payload=None):
        data=archive(payload or self.payload)
        return bp.read_package(data,bp.sha(data),RAW)
    def edit_meta(self,mutate):
        meta=bp.parse(self.payload['package.json']);mutate(meta);self.payload['package.json']=bp.canonical(meta)
    def test_valid_allowlist(self):
        self.assertEqual(set(self.read()['payload']),bp.PAYLOADS)
    def test_digest_required(self):
        data=archive(self.payload)
        for pin in (None,'x'*64,'0'*64):
            with self.assertRaises(bp.PackageError): bp.read_package(data,pin,RAW)
    def test_tampered_member(self):
        self.payload['licenses/NOTICE.txt']+=b'x'
        with self.assertRaises(bp.PackageError):self.read()
    def test_compatibility_gates(self):
        for key,value in [('runtime_abi','other'),('patcher_api',2),('schema',2),('package_version','dev'),('base_manifest_sha256','0'*64),('ordinary_profiles',{})]:
            with self.subTest(key=key):
                self.payload=fixture();self.edit_meta(lambda m:m.update({key:value}))
                with self.assertRaises(bp.PackageError):self.read()
    def test_source_and_traversal_rejected(self):
        for name in ('src/native.cpp','../outside','.git/config'):
            self.payload=fixture();self.payload[name]=b'private'
            with self.assertRaises(bp.PackageError):self.read()
    def test_custom_credentials_rejected(self):
        self.payload['config/servers.json'] = b'{"schema":1,"selected":"secret","custom":[{"password":"secret"}]}'
        self.edit_meta(lambda m:m['files'].update({'config/servers.json':{'size':len(self.payload['config/servers.json']),'sha256':bp.sha(self.payload['config/servers.json'])}}))
        with self.assertRaises(bp.PackageError):self.read()
    def test_duplicate_zip_rejected(self):
        data=archive(self.payload);b=io.BytesIO(data)
        with zipfile.ZipFile(b,'a') as z: z.writestr('package.json',self.payload['package.json'])
        data=b.getvalue()
        with self.assertRaises(bp.PackageError):bp.read_package(data,bp.sha(data),RAW)
    def test_symlink_rejected(self):
        b=io.BytesIO()
        with zipfile.ZipFile(b,'w') as z:
            for name,data in self.payload.items():
                i=zipfile.ZipInfo(name);i.create_system=3;i.external_attr=0o120777<<16;z.writestr(i,data)
        data=b.getvalue()
        with self.assertRaises(bp.PackageError):bp.read_package(data,bp.sha(data),RAW)
    def test_duplicate_json_rejected(self):
        self.payload['package.json']=b'{"schema":1,"schema":1}'
        with self.assertRaises(bp.PackageError):self.read()
    def test_runtime_target_rejected(self):
        data=bytearray(self.payload['runtime/libmhnet_native.dylib']);struct.pack_into('<I',data,4,7)
        with self.assertRaises(bp.PackageError):bp.runtime_info(data)
    def test_runtime_minimum_os_rejected(self):
        data=bytearray(self.payload['runtime/libmhnet_native.dylib'])
        struct.pack_into('<I',data,len(data)-12,99<<16)
        with self.assertRaises(bp.PackageError):bp.runtime_info(data)
    def test_unsupported_profile(self):
        with self.assertRaises(bp.PackageError):bp.compose(self.read(),json.loads(RAW),'iphone8')
    def test_overlay_bounds_and_overlap(self):
        for mode in ('bounds','overlap'):
            p=fixture();o=bp.parse(p['patches/overlay.json']);s=o['profiles']['ipad-air-m2']['steps']
            if mode=='bounds':s[0]['vaddr']='0x200000000'
            else:s.append(dict(s[0],id='mhnet.extra'))
            with self.assertRaises(bp.PackageError):bp.validate_overlay(o,json.loads(RAW),RAW)
    def test_repeat_import_update_and_reject_preserve(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);(root/'patches').mkdir();(root/'patches/mhfu-ios.json').write_bytes(RAW)
            src=root/'export.zip';data=archive(self.payload);src.write_bytes(data)
            self.assertEqual(bp.import_package(root,src,bp.sha(data)),'installed')
            stamp=(root/'patches/mhnet-package/package.zip').stat().st_mtime_ns
            self.assertEqual(bp.import_package(root,src,bp.sha(data)),'unchanged')
            self.assertEqual(stamp,(root/'patches/mhnet-package/package.zip').stat().st_mtime_ns)
            before=(root/'patches/mhnet-package-index.json').read_bytes()
            with self.assertRaises(bp.PackageError):bp.import_package(root,src,'0'*64)
            self.assertEqual(before,(root/'patches/mhnet-package-index.json').read_bytes())
            data=archive(fixture('0.0.2-test'));src.write_bytes(data);bp.import_package(root,src,bp.sha(data))
            self.assertEqual([x.name for x in (root/'patches/mhnet-package').iterdir()],['package.zip'])
            self.assertEqual(bp.installed(root)['metadata']['package_version'],'0.0.2-test')

@unittest.skipUnless(os.environ.get('MHNET_BINARY_PACKAGE') and os.environ.get('MHFU_GOLDEN'),'real local fixtures not selected')
class RealIntegrationTests(unittest.TestCase):
    def test_both_profiles_and_asset_refresh(self):
        data=Path(os.environ['MHNET_BINARY_PACKAGE']).read_bytes();p=bp.read_package(data,bp.sha(data),RAW)
        original=Path(os.environ['MHFU_GOLDEN'])/'mh_unite_original_arm64'
        with tempfile.TemporaryDirectory() as t:
            t=Path(t);src=t/'synthetic.ipa'
            (t/'patches').mkdir()
            (t/'patches/mhfu-ios.json').write_bytes(RAW)
            (t/'patches/index.json').write_bytes((ROOT/'patches/index.json').read_bytes())
            bp.import_package(t,Path(os.environ['MHNET_BINARY_PACKAGE']),bp.sha(data))
            directory=str(t/'patches')
            with zipfile.ZipFile(src,'w') as z:
                z.writestr('Payload/MH Unite.app/Info.plist',plistlib.dumps({'CFBundleExecutable':'MH Unite','CFBundleIdentifier':'test.fixture','CFBundleShortVersionString':'1.0'}))
                z.writestr('Payload/MH Unite.app/MH Unite',original.read_bytes())
                z.writestr('Payload/MH Unite.app/untouched',b'keep')
            for profile in p['overlay']['profiles']:
                with self.subTest(profile=profile):
                    out=t/(profile+'.ipa');report=engine.patch(src,out,mhnet=True,profile=profile,directory=directory)
                    self.assertEqual(report['binary_sha256'],p['overlay']['profiles'][profile]['result_sha256'])
                    # Degrade only a bundled runtime asset. Reimport/repatch refreshes it.
                    stale=t/(profile+'-stale.ipa')
                    with zipfile.ZipFile(out) as z,zipfile.ZipFile(stale,'w') as w:
                        for n in z.namelist():w.writestr(n,b'stale' if n.endswith('/Frameworks/libmhnet_native.dylib') else z.read(n))
                    refreshed=t/(profile+'-refreshed.ipa');engine.patch(stale,refreshed,mhnet=True,profile=profile,directory=directory)
                    with zipfile.ZipFile(refreshed) as z:
                        self.assertEqual(z.read('Payload/MH Unite.app/Frameworks/libmhnet_native.dylib'),p['payload']['runtime/libmhnet_native.dylib'])
                        self.assertEqual(z.read('Payload/MH Unite.app/untouched'),b'keep')
                        self.assertEqual(plistlib.loads(z.read('Payload/MH Unite.app/Info.plist'))['CFBundleIdentifier'],'test.fixture')
            with self.assertRaises(engine.PatchError):engine.patch(src,t/'reject.ipa',mhnet=True,profile='iphone8',directory=directory)
