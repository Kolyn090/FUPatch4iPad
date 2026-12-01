"""Optional LC_LOAD_DYLIB insertion (Stage 4C.1A) on synthetic Mach-O fixtures only."""
import contextlib
import hashlib
import io
import json
import os
import plistlib
import struct
import tempfile
import unittest
import zipfile
from pathlib import Path

from tests.common import make_synthetic_ipa
from mhfu_patch import dylib, engine
from mhfu_patch.__main__ import main as cli_main

BASE = 0x100000000
TEXT_SIZE = 0x100
LINKEDIT_SIZE = 0x100
LIBSYSTEM = '/usr/lib/libSystem.B.dylib'
NAME = 'libmhfu_test.dylib'
PATH = dylib.LOAD_PREFIX + NAME


def _segment(name, vmaddr, vmsize, fileoff, filesize, sections=()):
    body = struct.pack('<16sQQQQIIII', name.encode(), vmaddr, vmsize, fileoff, filesize,
                       5, 5, len(sections), 0)
    for section in sections:
        sect, offset, size, flags = section[:4]
        reloff, nreloc = section[4:] if len(section) > 4 else (0, 0)
        body += struct.pack('<16s16sQQIIIIIIII', sect.encode(), name.encode(),
                            vmaddr + offset, size, offset, 2, reloff, nreloc, flags, 0, 0, 0)
    return struct.pack('<II', dylib.LC_SEGMENT_64, 8 + len(body)) + body


def _dylib_cmd(cmd, path):
    raw = path.encode() + b'\0'
    size = (24 + len(raw) + 7) & ~7
    return (struct.pack('<IIIIII', cmd, size, 24, 2, 0x10000, 0x10000)
            + raw + b'\0' * (size - 24 - len(raw)))


def build(text_offset=0x1000, filetype=dylib.MH_EXECUTE, cputype=dylib.CPU_TYPE_ARM64,
          cpusubtype=0, cryptid=0, extra_dylibs=(), install_name=None, signature=True,
          platforms=(), text_section=None, text_reloc=(0, 0), extra_cmds=(), symtab=True,
          text_filesize=None, duplicate_text=False):
    """A small but structurally complete thin Mach-O: __PAGEZERO, __TEXT (one __text
    section and a zerofill section), __LINKEDIT, dylib references, encryption info and an
    optional code signature. Returns (bytes, text_offset)."""
    link_off = text_offset + TEXT_SIZE
    sect_off, sect_size = text_section or (text_offset, TEXT_SIZE)
    text = _segment('__TEXT', BASE, link_off, 0,
                    link_off if text_filesize is None else text_filesize,
                    [('__text', sect_off, sect_size, 0x80000400) + tuple(text_reloc),
                     ('__bss', link_off, 0x40, 0x1)])
    cmds = [_segment('__PAGEZERO', 0, BASE, 0, 0), text,
            _segment('__LINKEDIT', BASE + link_off, LINKEDIT_SIZE, link_off, LINKEDIT_SIZE)]
    if duplicate_text:
        cmds.append(text)
    if symtab:
        cmds.append(struct.pack('<IIIIII', dylib.LC_SYMTAB, 24, link_off, 2,
                                link_off + 0x20, 0x20))
    if install_name:
        cmds.append(_dylib_cmd(dylib.LC_ID_DYLIB, install_name))
    cmds.append(_dylib_cmd(dylib.LC_LOAD_DYLIB, LIBSYSTEM))
    for kind, platform, minos in platforms:
        if kind == 'build':
            cmds.append(struct.pack('<IIIIII', dylib.LC_BUILD_VERSION, 24, platform, minos,
                                    minos, 0))
        else:
            cmds.append(struct.pack('<IIII', dylib.LC_VERSION_MIN_IPHONEOS, 16, minos, minos))
    for cmd, path in extra_dylibs:
        cmds.append(_dylib_cmd(cmd, path))
    cmds.append(struct.pack('<IIIIII', dylib.LC_ENCRYPTION_INFO_64, 24, text_offset,
                            TEXT_SIZE, cryptid, 0))
    if signature:
        cmds.append(struct.pack('<IIII', dylib.LC_CODE_SIGNATURE, 16, link_off + 0x80, 0x80))
    cmds.extend(extra_cmds)
    table = b''.join(cmds)
    head = struct.pack('<IIIIIIII', dylib.MH_MAGIC_64, cputype, cpusubtype, filetype,
                       len(cmds), len(table), 0x200085, 0)
    data = bytearray(link_off + LINKEDIT_SIZE)
    data[:len(head) + len(table)] = head + table
    data[text_offset:text_offset + TEXT_SIZE] = bytes((i * 7 + 1) & 0xFF for i in range(TEXT_SIZE))
    data[link_off:] = b'\xAB' * LINKEDIT_SIZE
    return bytes(data), text_offset


IOS12 = ('build', dylib.PLATFORM_IOS, 0x000C0000)


def library(**kw):
    kw.setdefault('install_name', PATH)
    kw.setdefault('platforms', [IOS12])
    return build(filetype=dylib.MH_DYLIB, **kw)[0]


def commands_end(data):
    return 32 + struct.unpack_from('<I', data, 20)[0]


class LoadCommandTest(unittest.TestCase):
    def test_command_layout(self):
        raw = dylib.command_bytes(PATH)
        self.assertEqual(len(raw) % 8, 0)
        cmd, size, name_off, stamp, cur, compat = struct.unpack_from('<IIIIII', raw)
        self.assertEqual((cmd, size, name_off, stamp, cur, compat),
                         (dylib.LC_LOAD_DYLIB, len(raw), 24, 2, 0x10000, 0x10000))
        self.assertEqual(raw[24:24 + len(PATH)], PATH.encode())
        self.assertFalse(any(raw[24 + len(PATH):]))

    def test_valid_insertion(self):
        data, _ = build()
        before = dylib.analyze(data)
        out = dylib.inject(data, PATH)
        new = dylib.command_bytes(PATH)
        start = before['commands_end']
        self.assertEqual(len(out), len(data))
        ncmds, sizeofcmds = struct.unpack_from('<II', out, 16)
        self.assertEqual(ncmds, before['ncmds'] + 1)
        self.assertEqual(sizeofcmds, before['sizeofcmds'] + len(new))
        self.assertEqual(start % 8, 0)
        self.assertEqual(out[start:start + len(new)], new)
        # Existing commands byte-identical and still first, in order.
        self.assertEqual(out[32:start], data[32:start])
        after = dylib.analyze(out)
        self.assertEqual(after['dylibs'][:-1], before['dylibs'])
        self.assertEqual(after['dylibs'][-1], {'cmd': 'LC_LOAD_DYLIB', 'name': PATH})
        self.assertEqual(after['earliest_offset'], before['earliest_offset'])
        self.assertEqual(after['code_signature'], before['code_signature'])

    def test_exact_allowed_byte_changes(self):
        data, _ = build()
        out = dylib.inject(data, PATH)
        start = commands_end(data)
        end = start + len(dylib.command_bytes(PATH))
        for lo, hi in dylib.changed_ranges(data, out):
            self.assertTrue((16 <= lo and hi <= 24) or (start <= lo and hi <= end),
                            (lo, hi))
        # Everything from the first section on, including the signature blob, is untouched.
        self.assertEqual(out[0x1000:], data[0x1000:])

    def test_exact_fit_and_one_byte_short(self):
        size = len(dylib.command_bytes(PATH))
        data, _ = build()
        end = commands_end(data)
        tight, _ = build(text_offset=end + size)
        dylib.inject(tight, PATH)
        short, _ = build(text_offset=end + size - 8)
        with self.assertRaisesRegex(dylib.DylibError, 'insufficient header padding'):
            dylib.inject(short, PATH)

    def test_insufficient_padding(self):
        data, _ = build()
        none, _ = build(text_offset=commands_end(data))
        with self.assertRaisesRegex(dylib.DylibError, 'insufficient header padding'):
            dylib.inject(none, PATH)

    def test_nonzero_padding_rejected(self):
        data, _ = build()
        dirty = bytearray(data)
        dirty[commands_end(data) + 40] = 1
        with self.assertRaisesRegex(dylib.DylibError, 'not zero'):
            dylib.inject(bytes(dirty), PATH)

    def test_section_overlapping_commands(self):
        data, _ = build()
        with self.assertRaisesRegex(dylib.DylibError, 'overlaps the header or load commands'):
            dylib.analyze(build(text_offset=commands_end(data) - 8)[0])

    def test_malformed_tables(self):
        data, _ = build()
        cases = {}
        bad = bytearray(data)
        struct.pack_into('<I', bad, 32 + 4, 0x44)          # cmdsize not a multiple of 8
        cases['multiple of 8'] = bad
        bad = bytearray(data)
        struct.pack_into('<I', bad, 32 + 4, 0)             # cmdsize 0
        cases['zero size'] = bad
        bad = bytearray(data)
        struct.pack_into('<I', bad, 20, struct.unpack_from('<I', data, 20)[0] + 8)
        cases['sizeofcmds larger'] = bad
        bad = bytearray(data)
        struct.pack_into('<I', bad, 16, struct.unpack_from('<I', data, 16)[0] + 1)
        cases['ncmds larger'] = bad
        bad = bytearray(data)
        struct.pack_into('<I', bad, 16, 0)
        cases['ncmds zero'] = bad
        bad = bytearray(data)
        struct.pack_into('<I', bad, 20, len(data))
        cases['table past end'] = bad
        for label, blob in cases.items():
            with self.subTest(label), self.assertRaises(dylib.DylibError):
                dylib.inject(bytes(blob), PATH)

    def test_unterminated_dylib_name(self):
        data, _ = build()
        bad = bytearray(data)
        off = bytes(bad).find(LIBSYSTEM.encode())
        size = (24 + len(LIBSYSTEM) + 1 + 7) & ~7
        bad[off:off - 24 + size] = b'A' * (size - 24)
        with self.assertRaisesRegex(dylib.DylibError, 'NUL-terminated'):
            dylib.analyze(bytes(bad))

    def test_unsupported_architectures(self):
        cases = {
            'x86_64': build(cputype=0x01000007)[0],
            'arm64e': build(cpusubtype=2)[0],
            'armv7': build(cputype=0x0C)[0],
        }
        data, _ = build()
        cases['32-bit magic'] = struct.pack('<I', 0xFEEDFACE) + data[4:]
        cases['big-endian'] = struct.pack('>I', 0xFEEDFACF) + data[4:]
        cases['fat'] = struct.pack('>II', 0xCAFEBABE, 1) + data[8:]
        for label, blob in cases.items():
            with self.subTest(label), self.assertRaises(dylib.DylibError):
                dylib.inject(blob, PATH)

    def test_wrong_file_type(self):
        lib = library()
        with self.assertRaisesRegex(dylib.DylibError, 'file type'):
            dylib.inject(lib, PATH)

    def test_encrypted_rejected(self):
        with self.assertRaisesRegex(dylib.DylibError, 'encrypted'):
            dylib.inject(build(cryptid=1)[0], PATH)

    def test_repeated_injection_rejected(self):
        once = dylib.inject(build()[0], PATH)
        with self.assertRaisesRegex(dylib.DylibError, 'already references'):
            dylib.inject(once, PATH)

    def test_conflicting_dependencies(self):
        for cmd in dylib.DYLIB_REFERENCES:
            for path in (PATH, '/usr/lib/' + NAME, '@rpath/' + NAME):
                with self.subTest(cmd=cmd, path=path):
                    data, _ = build(extra_dylibs=[(cmd, path)])
                    with self.assertRaisesRegex(dylib.DylibError, 'already references'):
                        dylib.inject(data, PATH)

    def test_invalid_paths(self):
        names = ['', 'x', 'lib.so', 'a/b.dylib', '../x.dylib', '.hidden.dylib',
                 'sp ace.dylib', 'café.dylib', 'a' * 70 + '.dylib', 'x.dylib\0']
        for name in names:
            with self.subTest(name=name), self.assertRaises(dylib.DylibError):
                dylib.load_path_for(name)
        for path in ['/usr/lib/' + NAME, '@rpath/' + NAME, '@loader_path/' + NAME,
                     dylib.LOAD_PREFIX + 'sub/' + NAME, dylib.LOAD_PREFIX]:
            with self.subTest(path=path), self.assertRaises(dylib.DylibError):
                dylib.inject(build()[0], path)

    def test_truncated_input(self):
        data, _ = build()
        for cut in (0, 8, 31, 40, commands_end(data) - 4, 0x1000 + 0x10):
            with self.subTest(cut=cut), self.assertRaises(dylib.DylibError):
                dylib.inject(data[:cut], PATH)

    def test_without_signature(self):
        out = dylib.inject(build(signature=False)[0], PATH)
        self.assertIsNone(dylib.analyze(out)['code_signature'])

    def test_validate_dylib(self):
        self.assertEqual(dylib.validate_dylib(library()),
                         {'install_name': PATH, 'platform': 'iOS', 'minos': '12.0.0'})
        old = library(platforms=[('min', 0, 0x00070000)])
        self.assertEqual(dylib.validate_dylib(old)['minos'], '7.0.0')
        with self.assertRaisesRegex(dylib.DylibError, '0 LC_ID_DYLIB'):
            dylib.validate_dylib(library(install_name=None))
        for blob in (build()[0], library(cpusubtype=2), library(cputype=0x01000007), b'junk',
                     library(cryptid=1)):
            with self.subTest(len(blob)), self.assertRaises(dylib.DylibError):
                dylib.validate_dylib(blob)

    def test_dylib_platform_checks(self):
        cases = {
            'no platform': ([], '0 platform records'),
            'two platforms': ([IOS12, ('min', 0, 0x000C0000)], '2 platform records'),
            'simulator': ([('build', 7, 0x000C0000)], 'iOS Simulator'),
            'macOS': ([('build', 1, 0x000B0000)], 'macOS'),
            'catalyst': ([('build', 6, 0x000E0000)], 'Mac Catalyst'),
            'unknown': ([('build', 99, 0x000C0000)], 'platform 99'),
        }
        for label, (platforms, message) in cases.items():
            with self.subTest(label), self.assertRaisesRegex(dylib.DylibError, message):
                dylib.validate_dylib(library(platforms=platforms))


def raw_cmd(cmd, size, fields=b''):
    body = fields + b'\0' * (size - 8 - len(fields))
    return struct.pack('<II', cmd, size) + body[:size - 8]


def link_off(data):
    """File offset of the fixture's __LINKEDIT (= text_offset + TEXT_SIZE)."""
    return len(data) - LINKEDIT_SIZE


class StructureValidationTest(unittest.TestCase):
    """Stage 4C.1A refinements: command bounds, file ranges, encryption, platforms."""

    def rejects(self, pattern, **kw):
        data, _ = build(**kw)
        with self.assertRaisesRegex(dylib.DylibError, pattern):
            dylib.analyze(data)
        with self.assertRaises(dylib.DylibError):
            dylib.inject(data, PATH)

    def test_undersized_and_oversized_recognized_commands(self):
        commands = dict(dylib.FIXED_SIZE)
        for cmd, size in sorted(commands.items()):
            for bad in (size - 8, size + 8):
                if bad < 8:
                    continue
                with self.subTest(cmd=hex(cmd), size=bad):
                    self.rejects('has size %d, expected %d' % (bad, size),
                                 extra_cmds=[raw_cmd(cmd, bad)], signature=False)

    def test_fields_crossing_command_boundaries(self):
        name_past_end = struct.pack('<IIIIII', dylib.LC_LOAD_DYLIB, 32, 40, 2, 0, 0) + b'x' * 8
        self.rejects('name offset outside', extra_cmds=[name_past_end])
        unterminated_path = struct.pack('<III', dylib.LC_RPATH, 16, 12) + b'abcd'
        self.rejects('not NUL-terminated', extra_cmds=[unterminated_path])
        short_segment = raw_cmd(dylib.LC_SEGMENT_64, 64)
        self.rejects('short LC_SEGMENT_64', extra_cmds=[short_segment])
        sections_past = bytearray(_segment('__DATA', BASE * 2, 0, 0, 0))
        struct.pack_into('<I', sections_past, 64, 1)          # nsects 1 without the bytes
        self.rejects('section count', extra_cmds=[bytes(sections_past)])

    def test_build_version_tool_counts(self):
        cases = [(24, 1), (32, 0), (40, 1), (32, 2)]
        for size, ntools in cases:
            cmd = struct.pack('<IIIIII', dylib.LC_BUILD_VERSION, size, 2, 0xC0000, 0xC0000,
                              ntools) + b'\0' * (size - 24)
            with self.subTest(size=size, ntools=ntools):
                self.rejects('tool records', extra_cmds=[cmd])
        good = struct.pack('<IIIIII', dylib.LC_BUILD_VERSION, 32, 2, 0xC0000, 0xC0000, 1) \
            + struct.pack('<II', 3, 0x3000000)
        self.assertEqual(dylib.analyze(build(extra_cmds=[good])[0])['platforms'],
                         [(2, 0xC0000)])
        self.rejects('short LC_BUILD_VERSION', extra_cmds=[raw_cmd(dylib.LC_BUILD_VERSION, 16)])

    def test_invalid_platform_command_sizes(self):
        self.rejects('expected 16', extra_cmds=[raw_cmd(dylib.LC_VERSION_MIN_IPHONEOS, 24)])
        self.rejects('expected 16', extra_cmds=[raw_cmd(dylib.LC_VERSION_MIN_IPHONEOS, 8)])

    def test_invalid_section_extents(self):
        data, text = build()
        self.rejects('outside its segment', text_section=(text, 0x1000))
        self.rejects('outside its segment', text_section=(text - 0x10, 0x20), text_filesize=text)
        self.rejects('outside its segment', text_filesize=0)
        self.rejects('overlaps the header', text_section=(16, 0x40))

    def test_section_relocations_occupy_padding(self):
        data, _ = build()
        end = commands_end(data)
        tight, _ = build(text_reloc=(end + 8, 2))
        report = dylib.preflight(tight, PATH)
        self.assertEqual(report['earliest_offset'], end + 8)
        self.assertIn('relocations', report['earliest_content'])
        self.assertFalse(report['eligible'])
        with self.assertRaisesRegex(dylib.DylibError, 'insufficient header padding'):
            dylib.inject(tight, PATH)
        self.rejects('overlaps the header', text_reloc=(end - 8, 1))
        self.rejects('past the end', text_reloc=(len(data) - 4, 1))

    def test_out_of_range_linkedit_and_tables(self):
        data, _ = build()
        size = len(data)
        lo = link_off(data)
        cases = {
            'code signature': [raw_cmd(dylib.LC_CODE_SIGNATURE, 16,
                                       struct.pack('<II', size - 8, 16))],
            'function starts': [raw_cmd(dylib.LC_FUNCTION_STARTS, 16,
                                        struct.pack('<II', 8, 8))],
            'dyld info': [raw_cmd(dylib.LC_DYLD_INFO_ONLY, 48,
                                  struct.pack('<10I', 0, 0, lo, 0x1000, 0, 0, 0, 0, 0, 0))],
            'dysymtab': [raw_cmd(dylib.LC_DYSYMTAB, 80,
                                 struct.pack('<18I', *([0] * 12 + [lo, 0x100] + [0] * 4)))],
            'module table': [raw_cmd(dylib.LC_DYSYMTAB, 80,
                                     struct.pack('<18I', *([0] * 8 + [lo, 10] + [0] * 8)))],
        }
        for label, cmds in cases.items():
            with self.subTest(label):
                self.rejects('past the end|overlaps the header', extra_cmds=cmds,
                             signature=label != 'code signature')
        big_symtab = raw_cmd(dylib.LC_SYMTAB, 24, struct.pack('<IIII', lo, 100, lo, 4))
        self.rejects('symbol table', symtab=False, extra_cmds=[big_symtab])
        self.rejects('duplicate LC_CODE_SIGNATURE',
                     extra_cmds=[raw_cmd(dylib.LC_CODE_SIGNATURE, 16,
                                         struct.pack('<II', lo + 0x80, 0x80))])

    def test_duplicate_encryption_records(self):
        for first, second in ((1, 0), (0, 1), (0, 0)):
            data, _ = build(cryptid=first, extra_cmds=[raw_cmd(
                dylib.LC_ENCRYPTION_INFO_64, 24, struct.pack('<III', 0x1000, TEXT_SIZE, second))])
            with self.subTest(first=first, second=second):
                with self.assertRaisesRegex(dylib.DylibError, 'duplicate LC_ENCRYPTION_INFO_64'):
                    dylib.inject(data, PATH)

    def test_segments(self):
        self.rejects('duplicate segment __TEXT', duplicate_text=True)
        header_mapping = _segment('__DATA', BASE * 2, 0x1000, 0, 0x100)
        self.rejects('maps the header', extra_cmds=[header_mapping])
        data, _ = build()
        past = _segment('__DATA', BASE * 2, 0x1000, len(data) - 8, 0x100)
        self.rejects('runs past the end', extra_cmds=[past])

    def test_unrecognized_commands_rejected(self):
        for cmd in (0x31, 0x16, 0x21, 0x1, 0x24, 0x2D, 0x5):   # NOTE, TWOLEVEL_HINTS, ...
            with self.subTest(cmd=hex(cmd)):
                self.rejects('unsupported load command', extra_cmds=[raw_cmd(cmd, 16)])

    def test_lc_main_entry(self):
        data, text = build()
        good = raw_cmd(dylib.LC_MAIN, 24, struct.pack('<QQ', text, 0))
        dylib.inject(build(extra_cmds=[good])[0], PATH)
        for entry in (8, len(data) + 8):
            with self.subTest(entry=entry):
                self.rejects('LC_MAIN entry offset',
                             extra_cmds=[raw_cmd(dylib.LC_MAIN, 24, struct.pack('<QQ', entry, 0))])

    def test_no_incidental_exceptions(self):
        """Random corruption of the header and command table yields DylibError or a result."""
        import random
        data, _ = build(platforms=[IOS12], extra_cmds=[raw_cmd(dylib.LC_UUID, 24)])
        end = commands_end(data)
        rng = random.Random(4)
        for _ in range(3000):
            blob = bytearray(data)
            for _ in range(rng.randint(1, 4)):
                blob[rng.randrange(16, end)] = rng.randrange(256)
            try:
                dylib.preflight(bytes(blob), PATH)
            except dylib.DylibError:
                pass

    def test_trailing_newline_and_control_characters(self):
        for name in ('libx.dylib\n', 'libx.dylib\r\n', '\tlibx.dylib', 'lib\x00x.dylib',
                     'lib\x7fx.dylib', 'libx.dylib ', 'libx.dylib\x0b'):
            with self.subTest(name=repr(name)), self.assertRaises(dylib.DylibError):
                dylib.load_path_for(name)
            with self.subTest(path=repr(name)), self.assertRaises(dylib.DylibError):
                dylib.command_bytes(dylib.LOAD_PREFIX + name)

    def test_preflight_and_injection_agree(self):
        data, _ = build()
        end = commands_end(data)
        dirty = bytearray(data)
        dirty[end + 40] = 1
        far_dirty = bytearray(data)
        far_dirty[end + 200] = 1
        need = len(dylib.command_bytes(PATH))
        fixtures = {
            'good': data,
            'exact fit': build(text_offset=end + need)[0],
            'tight': build(text_offset=end + need - 8)[0],
            'dirty candidate range': bytes(dirty),
            'dirty beyond candidate': bytes(far_dirty),
            'duplicate': build(extra_dylibs=[(dylib.LC_LOAD_WEAK_DYLIB, '/x/' + NAME)])[0],
            'encrypted': build(cryptid=1)[0],
            'relocation in padding': build(text_reloc=(end + 16, 1))[0],
        }
        expected = {'good': True, 'exact fit': True, 'dirty beyond candidate': True}
        with tempfile.TemporaryDirectory() as tmp:
            for label, blob in fixtures.items():
                with self.subTest(label):
                    original = bytes(blob)
                    view = bytearray(blob)
                    report = dylib.preflight(view, PATH)
                    self.assertEqual(bytes(view), original)          # Read-only.
                    self.assertEqual(report['eligible'], expected.get(label, False),
                                     report['reasons'])
                    try:
                        dylib.inject(blob, PATH)
                        injected = True
                    except dylib.DylibError:
                        injected = False
                    self.assertEqual(injected, report['eligible'])
                    path = os.path.join(tmp, label.replace(' ', '_'))
                    with open(path, 'wb') as fh:
                        fh.write(blob)
                    out = io.StringIO()
                    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
                        code = cli_main(['macho-check', '--binary', path, '--name', NAME])
                    self.assertEqual(code == 0, report['eligible'])
                    self.assertEqual(Path(path).read_bytes(), original)
        far = dylib.preflight(bytes(far_dirty), PATH)
        self.assertFalse(far['whole_padding_zero'])
        self.assertTrue(far['insertion_range_zero'])


class EngineInjectionTest(unittest.TestCase):
    """The engine path on a synthetic patch set (one step inside __text)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = self.tmp.name
        self.exe, text = build()
        step_off = text + 0x20
        expect = self.exe[step_off:step_off + 4]
        replace = b'\x1f\x20\x03\xd5'
        steps = bytearray(self.exe)
        steps[step_off:step_off + 4] = replace
        self.steps_result = bytes(steps)
        manifest = {
            'schema': 1, 'id': 'synthetic', 'title': 'synthetic',
            'slice': {'vaddr_base': hex(BASE),
                      'source_sha256': [hashlib.sha256(self.exe).hexdigest()],
                      'result_sha256': hashlib.sha256(self.steps_result).hexdigest()},
            'features': [{'id': 'nop', 'title': 'nop'}],
            'binary_steps': [{'id': 'nop.1', 'feature': 'nop', 'vaddr': hex(BASE + step_off),
                              'expect': expect.hex(), 'replace': replace.hex()}],
        }
        with open(os.path.join(self.dir, 'index.json'), 'w') as fh:
            json.dump({'schema': 1, 'default': 'synthetic',
                       'sets': [{'id': 'synthetic', 'file': 'synthetic.json'}]}, fh)
        with open(os.path.join(self.dir, 'synthetic.json'), 'w') as fh:
            json.dump(manifest, fh)
        self.ipa = make_synthetic_ipa(os.path.join(self.dir, 'in.ipa'), self.exe)
        self.lib_path = os.path.join(self.dir, NAME)
        with open(self.lib_path, 'wb') as fh:
            fh.write(library())

    def tearDown(self):
        self.tmp.cleanup()

    def patch(self, out, **kw):
        return engine.patch(self.ipa, os.path.join(self.dir, out), directory=self.dir, **kw)

    def read(self, out, member):
        with zipfile.ZipFile(os.path.join(self.dir, out)) as zf:
            self.assertIsNone(zf.testzip())
            return zf.read(member) if member else set(zf.namelist())

    def test_default_behaviour_unchanged(self):
        report = self.patch('plain.ipa')
        self.assertIsNone(report['dylib'])
        self.assertEqual(self.read('plain.ipa', 'Payload/MH Unite.app/MH Unite'),
                         self.steps_result)
        names = self.read('plain.ipa', None)
        self.assertFalse([n for n in names if '/Frameworks/' in n])

    def test_injection(self):
        before = Path(self.ipa).read_bytes()
        plain = self.patch('plain.ipa')
        report = self.patch('inj.ipa', inject_dylib=self.lib_path)
        exe = self.read('inj.ipa', 'Payload/MH Unite.app/MH Unite')
        self.assertEqual(exe, dylib.inject(self.steps_result, PATH))
        self.assertEqual(report['slice_sha256'], plain['slice_sha256'])
        self.assertEqual(report['dylib']['slice_sha256'], hashlib.sha256(exe).hexdigest())
        self.assertEqual(report['dylib']['load_path'], PATH)
        self.assertEqual(report['dylib']['minos'], '12.0.0')
        self.assertEqual(report['dylib']['member'], 'Payload/MH Unite.app/Frameworks/' + NAME)
        self.assertTrue(report['dylib']['code_signature_present'])
        self.assertEqual(self.read('inj.ipa', report['dylib']['member']),
                         Path(self.lib_path).read_bytes())
        # Info.plist (bundle id, version, keys) identical to the non-injected build.
        self.assertEqual(plistlib.loads(self.read('inj.ipa', 'Payload/MH Unite.app/Info.plist')),
                         plistlib.loads(self.read('plain.ipa', 'Payload/MH Unite.app/Info.plist')))
        self.assertEqual(self.read('inj.ipa', None) - self.read('plain.ipa', None),
                         {report['dylib']['member']})
        self.assertEqual(Path(self.ipa).read_bytes(), before)    # Source IPA untouched.

    def test_identity_default_unchanged_and_explicit_override(self):
        self.patch('plain.ipa')
        plain = plistlib.loads(self.read('plain.ipa', 'Payload/MH Unite.app/Info.plist'))
        self.assertEqual(plain['CFBundleIdentifier'], 'test.mhfu.local')
        self.assertNotIn('CFBundleDisplayName', plain)
        report = self.patch('id.ipa', inject_dylib=self.lib_path, bundle_id='test.mhfu.local.probe',
                            display_name='MHFU Probe')
        self.assertEqual(report['identity'], {'CFBundleIdentifier': 'test.mhfu.local.probe',
                                              'CFBundleDisplayName': 'MHFU Probe'})
        changed = plistlib.loads(self.read('id.ipa', 'Payload/MH Unite.app/Info.plist'))
        self.assertEqual(changed['CFBundleIdentifier'], 'test.mhfu.local.probe')
        self.assertEqual(changed['CFBundleDisplayName'], 'MHFU Probe')
        for key in plain:
            if key != 'CFBundleIdentifier':
                self.assertEqual(changed[key], plain[key], key)
        self.assertIsNone(self.patch('plain2.ipa')['identity'])

    def test_local_network_usage_opt_in(self):
        # Stage 4C.2.3: only the explicit option adds the key; nothing else changes.
        self.patch('plain.ipa')
        plain = plistlib.loads(self.read('plain.ipa', 'Payload/MH Unite.app/Info.plist'))
        self.assertNotIn('NSLocalNetworkUsageDescription', plain)
        text = 'MHFU MHNet connects to a PRO server on your local network.'
        report = self.patch('net.ipa', inject_dylib=self.lib_path, bundle_id='test.mhfu.local.mhnet',
                            display_name='MHFU MHNet', local_network_usage=text)
        self.assertEqual(report['identity'], {'CFBundleIdentifier': 'test.mhfu.local.mhnet',
                                              'CFBundleDisplayName': 'MHFU MHNet',
                                              'NSLocalNetworkUsageDescription': text})
        changed = plistlib.loads(self.read('net.ipa', 'Payload/MH Unite.app/Info.plist'))
        self.assertEqual(changed['NSLocalNetworkUsageDescription'], text)
        self.assertEqual(set(changed) - set(plain), {'CFBundleDisplayName', 'NSLocalNetworkUsageDescription'})
        for key in plain:
            if key != 'CFBundleIdentifier':
                self.assertEqual(changed[key], plain[key], key)
        for bad in ('', ' lead', 'x' * 201, 'line\nbreak', 'caf\u00e9'):
            with self.subTest(bad=bad):
                self.assert_rejected('invalid local network', local_network_usage=bad)

    def test_invalid_identity_rejected_without_output(self):
        for kw in ({'bundle_id': 'bad id'}, {'bundle_id': 'nodot'}, {'bundle_id': 'a.b\n'},
                   {'bundle_id': 'a..b'}, {'display_name': ''}, {'display_name': 'x' * 31},
                   {'display_name': 'bad\nname'}, {'display_name': ' lead'}):
            with self.subTest(kw=kw):
                self.assert_rejected('invalid', **kw)

    def test_dry_run_validates_and_writes_nothing(self):
        report = self.patch('dry.ipa', inject_dylib=self.lib_path, dry_run=True)
        self.assertEqual(report['dylib']['padding_after'],
                         report['dylib']['padding_before'] - report['dylib']['command_size'])
        self.assertEqual(os.listdir(self.dir).count('dry.ipa'), 0)

    def assert_rejected(self, pattern, **kw):
        with self.assertRaisesRegex(engine.PatchError, pattern):
            self.patch('bad.ipa', **kw)
        self.assertFalse([n for n in os.listdir(self.dir) if n.startswith('bad.ipa')])

    def test_invalid_dylibs_fail_without_output(self):
        self.assert_rejected('dylib not found', inject_dylib=os.path.join(self.dir, 'no.dylib'))
        exe_as_lib = os.path.join(self.dir, 'libexe.dylib')
        with open(exe_as_lib, 'wb') as fh:
            fh.write(self.exe)
        self.assert_rejected('dylib rejected', inject_dylib=exe_as_lib)
        bad_name = os.path.join(self.dir, 'bad name.dylib')
        with open(bad_name, 'wb') as fh:
            fh.write(Path(self.lib_path).read_bytes())
        self.assert_rejected('invalid dylib file name', inject_dylib=bad_name)
        simulator = os.path.join(self.dir, 'libsim.dylib')
        with open(simulator, 'wb') as fh:
            fh.write(library(platforms=[('build', 7, 0x000C0000)]))
        self.assert_rejected('iOS Simulator', inject_dylib=simulator)

    def test_failure_after_writing_leaves_no_output(self):
        """A read-back mismatch after the .part file exists removes it and raises."""
        from unittest import mock
        from mhfu_patch import ziprewrite
        real = ziprewrite.read_member

        def corrupt(path, member):
            data = real(path, member)
            if path.endswith('.part') and member.endswith('/Frameworks/' + NAME):
                return data[:-1] + b'\xff'
            return data

        with mock.patch.object(ziprewrite, 'read_member', side_effect=corrupt):
            self.assert_rejected('dylib in output does not match', inject_dylib=self.lib_path)

    def test_existing_member_rejected(self):
        with zipfile.ZipFile(self.ipa, 'a') as zf:
            zf.writestr('Payload/MH Unite.app/Frameworks/' + NAME, b'x')
        self.assert_rejected('already contains', inject_dylib=self.lib_path)

    def test_insufficient_padding_fails_without_output(self):
        end = commands_end(self.exe)
        tight, text = build(text_offset=end)
        self.exe = tight
        self.setUp_manifest_for(tight, text)
        self.assert_rejected('insufficient header padding', inject_dylib=self.lib_path)

    def setUp_manifest_for(self, exe, text):
        step_off = text + 0x20
        steps = bytearray(exe)
        steps[step_off:step_off + 4] = b'\x1f\x20\x03\xd5'
        path = os.path.join(self.dir, 'synthetic.json')
        manifest = json.loads(Path(path).read_text())
        manifest['slice']['source_sha256'] = [hashlib.sha256(exe).hexdigest()]
        manifest['slice']['result_sha256'] = hashlib.sha256(bytes(steps)).hexdigest()
        manifest['binary_steps'][0].update(vaddr=hex(BASE + step_off),
                                           expect=exe[step_off:step_off + 4].hex())
        with open(path, 'w') as fh:
            json.dump(manifest, fh)
        os.remove(self.ipa)
        make_synthetic_ipa(self.ipa, exe)


class CliTest(unittest.TestCase):
    def run_cli(self, *args):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = cli_main(list(args))
        return code, out.getvalue(), err.getvalue()

    def test_macho_check(self):
        with tempfile.TemporaryDirectory() as tmp:
            good = os.path.join(tmp, 'good')
            with open(good, 'wb') as fh:
                fh.write(build()[0])
            code, out, _ = self.run_cli('macho-check', '--binary', good, '--json')
            self.assertEqual(code, 0)
            info = json.loads(out)
            self.assertTrue(info['eligible'])
            self.assertEqual(info['candidate_command_size'], 80)
            tight = os.path.join(tmp, 'tight')
            with open(tight, 'wb') as fh:
                fh.write(build(text_offset=commands_end(build()[0]))[0])
            self.assertEqual(self.run_cli('macho-check', '--binary', tight)[0], 2)
            code, _, err = self.run_cli('macho-check', '--binary', good, '--name', 'x/y.dylib')
            self.assertEqual(code, 2)
            self.assertIn('REJECTED', err)

    def test_patch_option_is_opt_in(self):
        from mhfu_patch.__main__ import build_parser
        args = build_parser().parse_args(['patch', '--ipa', 'a', '--out', 'b'])
        self.assertIsNone(args.inject_dylib)


if __name__ == '__main__':
    unittest.main()
