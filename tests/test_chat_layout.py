"""Chat binary integration and isolated original-converter regression checks.

No IPA packaging or application execution. Optional private-image checks require
MHFU_UI_BASELINE (the common baseline executable) and an installed Unicorn library.
"""
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

from mhfu_patch import manifest
from tools import build_ipad_patch as builder

ROOT = Path(__file__).resolve().parents[1]
BASELINE = Path(os.environ.get('MHFU_UI_BASELINE', ROOT.parent / 'FUPatch4iPad-analysis' / 'MH Unite'))
UNICORN = Path(os.environ.get('UNICORN_PREFIX', '/usr/local/opt/unicorn'))


@unittest.skipUnless(shutil.which('xcrun'), 'requires Xcode assembler')
class ChatPatchTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.layout = builder.assemble(builder.ASM_DIR / 'ui_layout_hook.s')
        cls.gesture = builder.assemble(builder.ASM_DIR / 'gesture_hook.s')
        cls.steps = builder.build_steps(cls.layout, cls.gesture)

    def test_float_constants_alignment_and_gap(self):
        for value, bits in ((12.5, 0x41480000), (76.5, 0x42990000),
                            (121.5, 0x42F30000), (247.5, 0x43778000)):
            self.assertEqual(struct.unpack('<I', struct.pack('<f', value))[0], bits)
        # Derive these from executing the assembled helpers, rather than testing
        # only a second list of constants.
        from tests.test_ipad_helpers import trace_layout
        rectangles = []
        for signature in ((8, 527, 527, 1), (0x800, 528, 528, 83)):
            c, g = bytearray(64), bytearray(128)
            struct.pack_into('<5I', c, 0, *signature, 0x10001)
            struct.pack_into('<I', g, 0, 99)
            struct.pack_into('<f', g, 0x14, 106)
            trace_layout(self.layout, c, g)
            x, y = struct.unpack_from('<2f', g, 0x10)
            w, h = struct.unpack_from('<2f', g, 0x20)
            self.assertEqual((w, h), struct.unpack_from('<2f', c, 0x20))
            rectangles.append((x, y, w, h))
        hamburger, chat = rectangles
        self.assertEqual(chat, (12.5, 247.5, 76.5, 121.5))
        self.assertEqual(chat[0] + chat[2], hamburger[0] + hamburger[2])
        self.assertEqual(chat[1] - (hamburger[1] + hamburger[3]), 20)

    def test_discontiguous_ranges_and_manifest(self):
        self.assertEqual(len(self.layout), 872)
        self.assertEqual(self.layout[200:0x200], bytes(312))
        step = self.steps[-2]
        self.assertEqual(int(step['vaddr'], 0), 0x10049EB00)
        self.assertEqual(bytes.fromhex(step['expect']), bytes(120))
        self.assertEqual(bytes.fromhex(step['replace']), self.layout[0x200:0x278])
        self.assertLessEqual(builder.GESTURE_CAVE + len(self.gesture), builder.UI_CHAT_CAVE)
        self.assertEqual(builder.UI_CHAT_CAVE + builder.UI_CHAT_SIZE, 0x10049EB78)
        ranges = sorted((int(s['vaddr'], 0), len(s['expect']) // 2) for s in self.steps)
        for (a, n), (b, _) in zip(ranges, ranges[1:]):
            self.assertLessEqual(a+n, b)
        m = manifest.load_set()
        profile = manifest.select_profile(m, 'ipad-air-m2')
        expected = {s['id']:s for s in profile['steps']}
        # Historical manifest names for the common layout helper stay stable.
        for s in self.steps:
            key = s['id'].replace('ipad.ui_layout.', 'ipad.hamburger.')
            if key == 'ipad.loading.horizontal_origin':
                continue  # Already carried by the iPad safe-area override.
            self.assertEqual({k:expected[key][k] for k in s if k != 'id'},
                             {k:v for k,v in s.items() if k != 'id'})

    @unittest.skipUnless(BASELINE.is_file(), 'requires private common baseline')
    def test_real_binary_guards_ranges_and_hash(self):
        source = BASELINE.read_bytes()
        result, steps = builder.build_patch(source)
        self.assertEqual(hashlib.sha256(result).hexdigest(), builder.RESULT_SHA256)
        self.assertEqual(len(result), len(source))
        restored = bytearray(result)
        for s in steps:
            a = int(s['vaddr'], 0) - builder.BASE
            old = bytes.fromhex(s['expect'])
            restored[a:a+len(old)] = old
        self.assertEqual(restored, source)  # Every byte outside all guarded ranges.
        self.assertEqual(source[0x49EB00:0x49EB7C], bytes(124))
        bad = bytearray(source)
        bad[0x49EB00] ^= 1
        with self.assertRaisesRegex(builder.BuildError, 'Original bytes mismatch: ipad.chat.cave'):
            builder.apply_steps(bad, [next(s for s in steps if s['id']=='ipad.chat.cave')])
        m = manifest.load_set()
        original = ROOT.parent / 'FUPatch4iPad-analysis/test-fixtures/mh_unite_original_arm64'
        if original.is_file():
            raw = original.read_bytes()
            self.assertIn(hashlib.sha256(raw).hexdigest(), m['slice']['source_sha256'])
            complete = builder.apply_steps(raw, manifest.profile_steps(m, 'ipad-air-m2'))
            self.assertEqual(complete, result)
        # Existing gesture helper matches both assembler output and the new image.
        self.assertEqual(result[0x49EA00:0x49EA9C], self.gesture)

    @unittest.skipUnless(BASELINE.is_file(), 'requires private common baseline')
    def test_optional_overlay_carries_ui_without_network_changes(self):
        from tools.prepare_mhnet_assets import add_ipad_chat, R8_IPAD_SHA
        overlay = json.loads((ROOT/'patches/mhnet/overlay.json').read_text())
        p = overlay['profiles']['ipad-air-m2']
        self.assertEqual(overlay['base_manifest_sha256'],
                         hashlib.sha256((ROOT/'patches/mhfu-ios.json').read_bytes()).hexdigest())
        self.assertEqual(hashlib.sha256(json.dumps(p['steps'], sort_keys=True).encode()).hexdigest(),
                         '319720a1fa22b0be32519bd0461deb30ec3992559ab554197a27d36388ef7470')
        source = BASELINE.read_bytes()
        current, _ = builder.build_patch(source)
        combined = builder.apply_steps(current, p['steps'])
        self.assertEqual(hashlib.sha256(combined).hexdigest(), p['result_sha256'])
        self.assertEqual(p['base_sha256'], builder.RESULT_SHA256)
        # Recover the pinned historical ordinary helper, then verify the same
        # unchanged MHNet overlay before and after the guarded UI upgrade.
        old = bytearray(current)
        for step in builder.build_focus_steps(builder.assemble(builder.ASM_DIR/'focus_cursor_hook.s')):
            offset = int(step['vaddr'], 0) - builder.BASE
            old[offset:offset+len(step['expect'])//2] = bytes.fromhex(step['expect'])
        old[0x49E968:0x49E96C] = bytes.fromhex('a1ffff54')
        old[0x49EB00:0x49EB78] = bytes(120)
        old[0x49EC00:0x49EC68] = bytes(104)
        previous = builder.apply_steps(old, p['steps'])
        self.assertEqual(hashlib.sha256(previous).hexdigest(), R8_IPAD_SHA)
        self.assertEqual(add_ipad_chat(previous), combined)
        for s in p['steps']:
            a = int(s['vaddr'], 0)
            n = len(s['expect']) // 2
            self.assertFalse(a < 0x10049EB78 and a+n > 0x10049EB00)
        for name, expected in overlay['assets'].items():
            self.assertEqual(hashlib.sha256((ROOT/'patches/mhnet'/name).read_bytes()).hexdigest(), expected)

    @unittest.skipUnless(BASELINE.is_file() and (UNICORN / 'lib/libunicorn.dylib').is_file(),
                         'requires private common baseline and Unicorn')
    def test_isolated_arm64_registers_and_original_converter(self):
        self.assertEqual(hashlib.sha256(BASELINE.read_bytes()).hexdigest(), builder.SOURCE_SHA256)
        with tempfile.TemporaryDirectory(prefix='mhfu-chat-test-') as directory:
            directory = Path(directory)
            executable, helper = directory/'converter-check', directory/'helper.bin'
            helper.write_bytes(self.layout)
            subprocess.run(['xcrun', 'clang++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-I'+str(UNICORN/'include'), '-L'+str(UNICORN/'lib'),
                            '-Wl,-rpath,'+str(UNICORN/'lib'), '-lunicorn',
                            str(ROOT/'tests/chat_layout_unicorn.cpp'), '-o', str(executable)],
                           check=True, text=True)
            result = subprocess.run([str(executable), str(BASELINE), str(helper)],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('isolated ARM64 checks PASS', result.stdout)
            print(result.stdout.strip())
