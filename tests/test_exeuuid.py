"""Stage 4C.2.4C: opt-in executable LC_UUID replacement (patch --executable-uuid)."""
import hashlib
import json
import os
import struct
import tempfile
import unittest
import uuid
import zipfile

from tests.common import make_synthetic_ipa
from tests.test_dylib import BASE, NAME, build, library, raw_cmd
from mhfu_patch import dylib, engine, exeuuid
from mhfu_patch.__main__ import build_parser

ORIGINAL = uuid.UUID('58CC55C7-60CA-3196-B5D2-0C2AEB64B32B')
BUNDLE = 'test.mhfu.local.mhnet'


def exe_with_uuid(*uuids, size=24):
    cmds = [raw_cmd(dylib.LC_UUID, size, u.bytes) for u in uuids]
    return build(extra_cmds=cmds)


def uuid_offset(data):
    return exeuuid.locate(data)[0]


class LocateApplyTest(unittest.TestCase):
    def test_locate_and_apply(self):
        data, _ = exe_with_uuid(ORIGINAL)
        at, current = exeuuid.locate(data)
        self.assertEqual(current, ORIGINAL)
        new = exeuuid.derive(ORIGINAL, BUNDLE)
        self.assertEqual(new, uuid.uuid5(ORIGINAL, BUNDLE))
        self.assertEqual(new.version, 5)
        out, report = exeuuid.apply(data, new)
        self.assertEqual(report, {'offset': at, 'old': str(ORIGINAL).upper(), 'new': str(new).upper()})
        diff = [i for i in range(len(data)) if data[i] != out[i]]
        self.assertTrue(diff and all(at <= i < at + 16 for i in diff))
        self.assertEqual(len(out), len(data))
        self.assertEqual(exeuuid.locate(out)[1], new)

    def test_derive_is_deterministic_and_identity_specific(self):
        self.assertEqual(exeuuid.derive(ORIGINAL, BUNDLE), exeuuid.derive(ORIGINAL, BUNDLE))
        self.assertNotEqual(exeuuid.derive(ORIGINAL, BUNDLE), exeuuid.derive(ORIGINAL, BUNDLE + '2'))
        self.assertEqual(str(exeuuid.derive(ORIGINAL, 'local.fupatch.mhfu.mhnet')).upper(),
                         'CCC8302E-3FAC-5C3F-A2BE-E23DD4ED324A')   # The documented experiment value.
        with self.assertRaises(exeuuid.UuidError):
            exeuuid.derive(ORIGINAL, '')

    def test_refusals(self):
        data, _ = exe_with_uuid(ORIGINAL)
        with self.assertRaisesRegex(exeuuid.UuidError, 'equals'):
            exeuuid.apply(data, ORIGINAL)
        with self.assertRaisesRegex(exeuuid.UuidError, 'nil'):
            exeuuid.apply(data, uuid.UUID(int=0))
        ncs = uuid.UUID('12345678-1234-1234-0234-123456789abc')        # NCS variant.
        with self.assertRaisesRegex(exeuuid.UuidError, 'RFC 4122'):
            exeuuid.apply(data, ncs)
        at = uuid_offset(data)
        with self.assertRaisesRegex(exeuuid.UuidError, 'overlaps'):
            exeuuid.apply(data, uuid.uuid4(), protected=[(at + 15, 2)])
        exeuuid.apply(data, uuid.uuid4(), protected=[(at + 16, 2), (at - 2, 2)])   # Adjacent: fine.
        with self.assertRaisesRegex(exeuuid.UuidError, 'exactly one'):
            exeuuid.locate(build()[0])                                    # No LC_UUID.
        with self.assertRaisesRegex(exeuuid.UuidError, 'exactly one'):
            exeuuid.locate(exe_with_uuid(ORIGINAL, uuid.uuid4())[0])      # Two.
        with self.assertRaisesRegex(exeuuid.UuidError, 'unsupported'):
            exeuuid.locate(library())                                     # Not MH_EXECUTE.
        with self.assertRaisesRegex(exeuuid.UuidError, 'unsupported'):
            exeuuid.locate(exe_with_uuid(ORIGINAL, size=32)[0])           # Wrong command size.

    def test_parse_request(self):
        self.assertEqual(exeuuid.parse_request('derive'), exeuuid.DERIVE)
        self.assertEqual(exeuuid.parse_request(str(ORIGINAL).lower()), ORIGINAL)
        for bad in ('', 'Derive', '58CC55C760CA3196B5D20C2AEB64B32B', '{58CC55C7-60CA-3196-B5D2-0C2AEB64B32B}',
                    '00000000-0000-0000-0000-000000000000', '58CC55C7-60CA-3196-B5D2-0C2AEB64B32', None):
            with self.subTest(bad=bad), self.assertRaises(exeuuid.UuidError):
                exeuuid.parse_request(bad)


class EngineUuidTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = self.tmp.name
        self.exe, text = exe_with_uuid(ORIGINAL)
        step_off = text + 0x20
        expect = self.exe[step_off:step_off + 4]
        replace = b'\x1f\x20\x03\xd5'
        steps = bytearray(self.exe)
        steps[step_off:step_off + 4] = replace
        self.steps_result = bytes(steps)
        manifest = {
            'schema': 1, 'id': 'synthetic', 'title': 'synthetic',
            'slice': {'vaddr_base': hex(BASE), 'source_sha256': [hashlib.sha256(self.exe).hexdigest()],
                      'result_sha256': hashlib.sha256(self.steps_result).hexdigest()},
            'features': [{'id': 'nop', 'title': 'nop'}],
            'binary_steps': [{'id': 'nop.1', 'feature': 'nop', 'vaddr': hex(BASE + step_off),
                              'expect': expect.hex(), 'replace': replace.hex()}],
        }
        with open(os.path.join(self.dir, 'index.json'), 'w') as fh:
            json.dump({'schema': 1, 'default': 'synthetic', 'sets': [{'id': 'synthetic', 'file': 'synthetic.json'}]}, fh)
        with open(os.path.join(self.dir, 'synthetic.json'), 'w') as fh:
            json.dump(manifest, fh)
        self.ipa = make_synthetic_ipa(os.path.join(self.dir, 'in.ipa'), self.exe)
        self.lib = os.path.join(self.dir, NAME)
        with open(self.lib, 'wb') as fh:
            fh.write(library())

    def tearDown(self):
        self.tmp.cleanup()

    def patch(self, out, **kw):
        return engine.patch(self.ipa, os.path.join(self.dir, out), directory=self.dir, **kw)

    def member(self, out, name):
        with zipfile.ZipFile(os.path.join(self.dir, out)) as zf:
            self.assertIsNone(zf.testzip())
            return zf.read(name)

    def exe_of(self, out):
        return self.member(out, 'Payload/MH Unite.app/MH Unite')

    def test_default_unchanged(self):
        report = self.patch('plain.ipa')
        self.assertIsNone(report['executable_uuid'])
        self.assertEqual(self.exe_of('plain.ipa'), self.steps_result)
        self.assertIsNone(build_parser().parse_args(['patch', '--ipa', 'a', '--out', 'b']).executable_uuid)

    def test_derive_with_injection_changes_only_the_uuid(self):
        base = self.patch('base.ipa', inject_dylib=self.lib, bundle_id=BUNDLE, display_name='MHFU MHNet')
        report = self.patch('uuid.ipa', inject_dylib=self.lib, bundle_id=BUNDLE, display_name='MHFU MHNet',
                            executable_uuid='derive')
        eu = report['executable_uuid']
        expected = exeuuid.derive(ORIGINAL, BUNDLE)
        self.assertEqual((eu['old'], eu['new'], eu['method']), (str(ORIGINAL).upper(), str(expected).upper(), 'derive'))
        a, b = self.exe_of('base.ipa'), self.exe_of('uuid.ipa')
        diff = [i for i in range(len(a)) if a[i] != b[i]]
        self.assertEqual(len(a), len(b))
        self.assertTrue(diff and all(eu['offset'] <= i < eu['offset'] + 16 for i in diff))
        self.assertEqual(exeuuid.locate(b)[1], expected)
        self.assertEqual(report['final_slice_sha256'], hashlib.sha256(b).hexdigest())
        self.assertEqual(report['dylib']['slice_sha256'], hashlib.sha256(b).hexdigest())
        self.assertEqual(report['applied'], base['applied'])
        for name in ('Payload/MH Unite.app/Info.plist', 'Payload/MH Unite.app/Frameworks/' + NAME):
            self.assertEqual(self.member('base.ipa', name), self.member('uuid.ipa', name))
        self.assertEqual(report['slice_sha256'], base['slice_sha256'])     # Steps result unchanged.

    def test_explicit_uuid_without_injection(self):
        target = uuid.uuid4()
        report = self.patch('x.ipa', executable_uuid=str(target))
        self.assertEqual(report['executable_uuid']['new'], str(target).upper())
        self.assertEqual(exeuuid.locate(self.exe_of('x.ipa'))[1], target)

    def test_refusals_write_nothing(self):
        for kw, pattern in (({'executable_uuid': 'derive'}, 'requires --bundle-id'),
                            ({'executable_uuid': 'nope'}, 'invalid executable UUID'),
                            ({'executable_uuid': str(ORIGINAL)}, 'equals'),
                            ({'executable_uuid': 'derive', 'bundle_id': BUNDLE, 'keep_fat': True}, 'thin arm64')):
            with self.subTest(kw=kw):
                with self.assertRaisesRegex(engine.PatchError, pattern):
                    self.patch('bad.ipa', **kw)
                self.assertFalse([n for n in os.listdir(self.dir) if n.startswith('bad.ipa')])

    def test_executable_without_uuid_is_refused(self):
        exe, text = build()
        ipa = make_synthetic_ipa(os.path.join(self.dir, 'nouuid.ipa'), exe)
        step_off = text + 0x20
        steps = bytearray(exe); steps[step_off:step_off + 4] = b'\x1f\x20\x03\xd5'
        with open(os.path.join(self.dir, 'synthetic.json')) as fh:
            manifest = json.load(fh)
        manifest['slice']['source_sha256'] = [hashlib.sha256(exe).hexdigest()]
        manifest['slice']['result_sha256'] = hashlib.sha256(bytes(steps)).hexdigest()
        manifest['binary_steps'][0]['expect'] = exe[step_off:step_off + 4].hex()
        with open(os.path.join(self.dir, 'synthetic.json'), 'w') as fh:
            json.dump(manifest, fh)
        with self.assertRaisesRegex(engine.PatchError, 'exactly one LC_UUID'):
            engine.patch(ipa, os.path.join(self.dir, 'out.ipa'), directory=self.dir, executable_uuid=str(uuid.uuid4()))
        self.assertFalse(os.path.exists(os.path.join(self.dir, 'out.ipa')))


if __name__ == '__main__':
    unittest.main()
