"""Optional LC_LOAD_DYLIB insertion for a thin arm64 MH_EXECUTE slice.

Used only when explicitly requested (``patch --inject-dylib``). Nothing here runs on the
default patch path. The insertion is append-only inside the existing header padding:

* the new command is placed directly after the last existing load command;
* only ``ncmds``, ``sizeofcmds`` (header bytes 16..23) and the new command's bytes change;
* no section, segment, symbol table or code signature offset moves.

Every structural doubt is an error (``DylibError``); there is no partial result.
"""
import re
import struct

MH_MAGIC_64 = 0xFEEDFACF
CPU_TYPE_ARM64 = 0x0100000C
CPU_SUBTYPE_ARM64_ALL = 0
MH_EXECUTE = 0x2
MH_DYLIB = 0x6
HEADER_SIZE = 32

LC_REQ_DYLD = 0x80000000
LC_SYMTAB = 0x2
LC_DYSYMTAB = 0xB
LC_LOAD_DYLIB = 0xC
LC_ID_DYLIB = 0xD
LC_LOAD_DYLINKER = 0xE
LC_LOAD_WEAK_DYLIB = 0x18 | LC_REQ_DYLD
LC_SEGMENT_64 = 0x19
LC_UUID = 0x1B
LC_RPATH = 0x1C | LC_REQ_DYLD
LC_CODE_SIGNATURE = 0x1D
LC_SEGMENT_SPLIT_INFO = 0x1E
LC_REEXPORT_DYLIB = 0x1F | LC_REQ_DYLD
LC_LAZY_LOAD_DYLIB = 0x20
LC_DYLD_INFO = 0x22
LC_DYLD_INFO_ONLY = 0x22 | LC_REQ_DYLD
LC_LOAD_UPWARD_DYLIB = 0x23 | LC_REQ_DYLD
LC_VERSION_MIN_IPHONEOS = 0x25
LC_FUNCTION_STARTS = 0x26
LC_MAIN = 0x28 | LC_REQ_DYLD
LC_DATA_IN_CODE = 0x29
LC_SOURCE_VERSION = 0x2A
LC_DYLIB_CODE_SIGN_DRS = 0x2B
LC_ENCRYPTION_INFO_64 = 0x2C
LC_LINKER_OPTIMIZATION_HINT = 0x2E
LC_BUILD_VERSION = 0x32
LC_DYLD_EXPORTS_TRIE = 0x33 | LC_REQ_DYLD
LC_DYLD_CHAINED_FIXUPS = 0x34 | LC_REQ_DYLD
PLATFORM_IOS = 2
PLATFORM_NAMES = {1: 'macOS', 2: 'iOS', 3: 'tvOS', 4: 'watchOS', 5: 'bridgeOS',
                  6: 'Mac Catalyst', 7: 'iOS Simulator', 8: 'tvOS Simulator',
                  9: 'watchOS Simulator', 10: 'DriverKit', 11: 'visionOS',
                  12: 'visionOS Simulator'}

DYLIB_REFERENCES = {
    LC_LOAD_DYLIB: 'LC_LOAD_DYLIB',
    LC_LOAD_WEAK_DYLIB: 'LC_LOAD_WEAK_DYLIB',
    LC_LAZY_LOAD_DYLIB: 'LC_LAZY_LOAD_DYLIB',
    LC_REEXPORT_DYLIB: 'LC_REEXPORT_DYLIB',
    LC_LOAD_UPWARD_DYLIB: 'LC_LOAD_UPWARD_DYLIB',
}
# linkedit_data_command variants: 16 bytes, (dataoff, datasize) into __LINKEDIT.
LINKEDIT_DATA = (LC_CODE_SIGNATURE, LC_SEGMENT_SPLIT_INFO, LC_FUNCTION_STARTS,
                 LC_DATA_IN_CODE, LC_DYLIB_CODE_SIGN_DRS, LC_LINKER_OPTIMIZATION_HINT,
                 LC_DYLD_EXPORTS_TRIE, LC_DYLD_CHAINED_FIXUPS)
# Commands known to carry no file offsets beyond what is validated here. Anything not
# listed in analyze() is rejected rather than assumed harmless.
FIXED_SIZE = {LC_SYMTAB: 24, LC_DYSYMTAB: 80, LC_DYLD_INFO: 48, LC_DYLD_INFO_ONLY: 48,
              LC_ENCRYPTION_INFO_64: 24, LC_VERSION_MIN_IPHONEOS: 16, LC_UUID: 24,
              LC_SOURCE_VERSION: 16, LC_MAIN: 24}
FIXED_SIZE.update({cmd: 16 for cmd in LINKEDIT_DATA})
NLIST_64 = 16
RELOCATION_INFO = 8
DYLIB_MODULE_64 = 56
TOC_ENTRY = 8
ZEROFILL_TYPES = (0x1, 0xC, 0x12)   # S_ZEROFILL, S_GB_ZEROFILL, S_THREAD_LOCAL_ZEROFILL
SECTION_TYPE_MASK = 0xFF

# Documented bundle-relative location: <App>.app/Frameworks/<name>.dylib.
LOAD_PREFIX = '@executable_path/Frameworks/'
NAME_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9._-]{0,62}\.dylib')
DYLIB_TIMESTAMP = 2                 # The value ld64 writes.
DYLIB_VERSION = 0x00010000          # 1.0.0 current and compatibility version.


class DylibError(ValueError):
    pass


def _u32(data, off):
    return struct.unpack_from('<I', data, off)[0]


def _cstring(data, start, end, what):
    raw = bytes(data[start:end])
    nul = raw.find(b'\0')
    if nul < 0:
        raise DylibError('%s is not NUL-terminated' % what)
    try:
        return raw[:nul].decode('ascii')
    except UnicodeDecodeError:
        raise DylibError('%s is not ASCII' % what)


def load_path_for(name):
    """The load-command path for a dylib file name, after full-string validation."""
    if not isinstance(name, str) or not NAME_RE.fullmatch(name) or '..' in name:
        raise DylibError('invalid dylib file name %r (expected [A-Za-z0-9._-]+.dylib)' % (name,))
    return LOAD_PREFIX + name


def validate_load_path(path):
    if not isinstance(path, str) or not path.startswith(LOAD_PREFIX):
        raise DylibError('dylib path must start with %s' % LOAD_PREFIX)
    load_path_for(path[len(LOAD_PREFIX):])
    return path


def command_bytes(path):
    """A dylib_command for ``path``: 24-byte header, path, NUL, zero padding to 8."""
    validate_load_path(path)
    encoded = path.encode('ascii') + b'\0'
    size = (24 + len(encoded) + 7) & ~7
    head = struct.pack('<IIIIII', LC_LOAD_DYLIB, size, 24, DYLIB_TIMESTAMP,
                       DYLIB_VERSION, DYLIB_VERSION)
    return head + encoded + b'\0' * (size - 24 - len(encoded))


def analyze(data, filetype=MH_EXECUTE):
    """Strict layout report for a thin little-endian arm64 Mach-O.

    Narrowly supports the load commands of the supported MHFU executable and of
    Xcode-built iOS dylibs. Every recognized command has its exact structure size checked
    before its fields are read; every file range it references is checked against the
    file length and must lie after the load-command table. Unrecognized commands, which
    could reference file data this parser does not understand, are rejected.
    Raises DylibError for anything unsupported or ambiguous.
    """
    try:
        return _analyze(data, filetype)
    except struct.error as exc:      # Defensive: every read is bounds-checked first.
        raise DylibError('malformed Mach-O: %s' % exc)


def _analyze(data, filetype):
    length = len(data)
    if length < HEADER_SIZE:
        raise DylibError('truncated Mach-O header')
    magic, cpu, sub, ftype, ncmds, sizeofcmds, flags, reserved = struct.unpack_from(
        '<IIIIIIII', data, 0)
    if magic != MH_MAGIC_64:
        raise DylibError('unsupported Mach-O magic %#x (thin 64-bit little-endian only)' % magic)
    if cpu != CPU_TYPE_ARM64 or (sub & 0x00FFFFFF) != CPU_SUBTYPE_ARM64_ALL:
        raise DylibError('unsupported architecture cputype %#x subtype %#x (arm64 only)'
                         % (cpu, sub))
    if ftype != filetype:
        raise DylibError('unexpected Mach-O file type %d (expected %d)' % (ftype, filetype))
    if ncmds == 0 or sizeofcmds == 0:
        raise DylibError('empty load-command table')
    end = HEADER_SIZE + sizeofcmds
    if end > length:
        raise DylibError('load-command table runs past the end of the file')

    dylibs, id_names, platforms, encryption = [], [], [], []
    ranges = []                       # (description, start, stop) of occupied file data
    segments = {}
    code_signature = None

    def occupy(what, start, count, unit=1):
        """Record [start, start + count * unit) if nonempty, after bounds checks."""
        if not count:
            return
        stop = start + count * unit
        if start < end:
            raise DylibError('%s at %#x overlaps the header or load commands' % (what, start))
        if stop > length:
            raise DylibError('%s [%#x, %#x) runs past the end of the file (%#x)'
                             % (what, start, stop, length))
        ranges.append((what, start, stop))

    off = HEADER_SIZE
    for index in range(ncmds):
        if off + 8 > end:
            raise DylibError('load command %d runs past sizeofcmds' % index)
        cmd, size = struct.unpack_from('<II', data, off)
        if size < 8 or size % 8 or off + size > end:
            raise DylibError('malformed load command %d (cmd %#x, size %d)' % (index, cmd, size))
        expected = FIXED_SIZE.get(cmd)
        if expected is not None and size != expected:
            raise DylibError('load command %d (cmd %#x) has size %d, expected %d'
                             % (index, cmd, size, expected))
        if cmd == LC_SEGMENT_64:
            if size < 72:
                raise DylibError('short LC_SEGMENT_64')
            segname = bytes(data[off + 8:off + 24]).rstrip(b'\0').decode('ascii', 'replace')
            vmaddr, vmsize, fileoff, filesize = struct.unpack_from('<QQQQ', data, off + 24)
            nsects = _u32(data, off + 64)
            if 72 + nsects * 80 != size:
                raise DylibError('segment %s section count does not match its size' % segname)
            if segname in segments:
                raise DylibError('duplicate segment %s' % segname)
            if fileoff + filesize > length:
                raise DylibError('segment %s runs past the end of the file' % segname)
            segments[segname] = {'fileoff': fileoff, 'filesize': filesize, 'vmaddr': vmaddr}
            if segname != '__TEXT' and filesize:
                if fileoff == 0:
                    raise DylibError('segment %s maps the header; only __TEXT may' % segname)
                occupy('segment ' + segname, fileoff, filesize)
            for s in range(nsects):
                so = off + 72 + s * 80
                sectname = bytes(data[so:so + 16]).rstrip(b'\0').decode('ascii', 'replace')
                ssize = struct.unpack_from('<Q', data, so + 40)[0]
                soffset, _align, reloff, nreloc, sflags = struct.unpack_from('<IIIII', data, so + 48)
                label = 'section %s,%s' % (segname, sectname)
                occupy(label + ' relocations', reloff, nreloc, RELOCATION_INFO)
                if (sflags & SECTION_TYPE_MASK) in ZEROFILL_TYPES or ssize == 0:
                    continue
                if not filesize or soffset < fileoff or soffset + ssize > fileoff + filesize:
                    raise DylibError('%s [%#x, %#x) lies outside its segment file range'
                                     % (label, soffset, soffset + ssize))
                occupy(label, soffset, ssize)
        elif cmd in DYLIB_REFERENCES or cmd == LC_ID_DYLIB:
            if size < 24:
                raise DylibError('short dylib command')
            name_off = _u32(data, off + 8)
            if name_off < 24 or name_off >= size:
                raise DylibError('dylib name offset outside its command')
            name = _cstring(data, off + name_off, off + size, 'dylib name')
            if cmd == LC_ID_DYLIB:
                id_names.append(name)
            else:
                dylibs.append({'cmd': DYLIB_REFERENCES[cmd], 'name': name})
        elif cmd in (LC_LOAD_DYLINKER, LC_RPATH):
            if size < 16:
                raise DylibError('short path command %#x' % cmd)
            name_off = _u32(data, off + 8)
            if name_off < 12 or name_off >= size:
                raise DylibError('path offset outside command %#x' % cmd)
            _cstring(data, off + name_off, off + size, 'path')
        elif cmd == LC_SYMTAB:
            symoff, nsyms, stroff, strsize = struct.unpack_from('<IIII', data, off + 8)
            occupy('symbol table', symoff, nsyms, NLIST_64)
            occupy('string table', stroff, strsize)
        elif cmd == LC_DYSYMTAB:
            f = struct.unpack_from('<18I', data, off + 8)
            occupy('table of contents', f[6], f[7], TOC_ENTRY)
            occupy('module table', f[8], f[9], DYLIB_MODULE_64)
            occupy('external references', f[10], f[11], 4)
            occupy('indirect symbols', f[12], f[13], 4)
            occupy('external relocations', f[14], f[15], RELOCATION_INFO)
            occupy('local relocations', f[16], f[17], RELOCATION_INFO)
        elif cmd in (LC_DYLD_INFO, LC_DYLD_INFO_ONLY):
            f = struct.unpack_from('<10I', data, off + 8)
            for i, what in enumerate(('rebase', 'bind', 'weak bind', 'lazy bind', 'export')):
                occupy('dyld info ' + what, f[2 * i], f[2 * i + 1])
        elif cmd in LINKEDIT_DATA:
            dataoff, datasize = struct.unpack_from('<II', data, off + 8)
            occupy('linkedit data %#x' % cmd, dataoff, datasize)
            if cmd == LC_CODE_SIGNATURE:
                if code_signature is not None:
                    raise DylibError('duplicate LC_CODE_SIGNATURE')
                code_signature = {'dataoff': dataoff, 'datasize': datasize}
        elif cmd == LC_ENCRYPTION_INFO_64:
            cryptoff, cryptsize, cryptid = struct.unpack_from('<III', data, off + 8)
            if encryption:
                raise DylibError('duplicate LC_ENCRYPTION_INFO_64')
            occupy('encryption range', cryptoff, cryptsize)
            encryption.append(cryptid)
        elif cmd == LC_VERSION_MIN_IPHONEOS:
            platforms.append((PLATFORM_IOS, _u32(data, off + 8)))
        elif cmd == LC_BUILD_VERSION:
            if size < 24:
                raise DylibError('short LC_BUILD_VERSION')
            platform, minos, _sdk, ntools = struct.unpack_from('<IIII', data, off + 8)
            if size != 24 + ntools * 8:
                raise DylibError('LC_BUILD_VERSION size %d does not match %d tool records'
                                 % (size, ntools))
            platforms.append((platform, minos))
        elif cmd == LC_MAIN:
            entryoff = struct.unpack_from('<Q', data, off + 8)[0]
            if entryoff < end or entryoff >= length:
                raise DylibError('LC_MAIN entry offset %#x outside the file contents' % entryoff)
        elif cmd in (LC_UUID, LC_SOURCE_VERSION):
            pass
        else:
            raise DylibError('unsupported load command %#x (index %d); it may reference '
                             'file data this checker does not validate' % (cmd, index))
        off += size
    if off != end:
        raise DylibError('load commands occupy %d bytes but sizeofcmds is %d'
                         % (off - HEADER_SIZE, sizeofcmds))
    text = segments.get('__TEXT')
    if text is None or text['fileoff'] != 0:
        raise DylibError('no __TEXT segment mapping the header at file offset 0')
    if not ranges:
        raise DylibError('no file-backed content found after the header')
    earliest_name, earliest, _stop = min(ranges, key=lambda item: item[1])
    if earliest > text['filesize']:
        raise DylibError('earliest content lies outside the __TEXT segment')
    return {
        'ncmds': ncmds,
        'sizeofcmds': sizeofcmds,
        'flags': flags,
        'commands_end': end,
        'earliest_offset': earliest,
        'earliest_content': earliest_name,
        'padding': earliest - end,
        'whole_padding_zero': not any(data[end:earliest]),
        'dylibs': dylibs,
        'id_names': id_names,
        'platforms': platforms,
        'code_signature': code_signature,
        'cryptid': encryption[0] if encryption else None,
        'text_filesize': text['filesize'],
    }


def _version(value):
    return '%d.%d.%d' % (value >> 16, (value >> 8) & 0xFF, value & 0xFF)


def validate_dylib(data):
    """Check that ``data`` is a thin arm64 iOS-device MH_DYLIB.

    Requires exactly one LC_ID_DYLIB and exactly one platform record (LC_BUILD_VERSION or
    LC_VERSION_MIN_IPHONEOS) naming the iOS device platform; simulator, Mac Catalyst, macOS
    and other platforms are rejected. Returns {'install_name', 'platform', 'minos'}. The
    minimum OS is reported, not compared: it only limits which devices can launch the app.
    """
    try:
        info = analyze(data, filetype=MH_DYLIB)
    except DylibError as exc:
        raise DylibError('dylib rejected: %s' % exc)
    if info['cryptid']:
        raise DylibError('dylib rejected: encrypted')
    if len(info['id_names']) != 1:
        raise DylibError('dylib rejected: %d LC_ID_DYLIB commands (expected 1)'
                         % len(info['id_names']))
    if len(info['platforms']) != 1:
        raise DylibError('dylib rejected: %d platform records (expected one LC_BUILD_VERSION '
                         'or LC_VERSION_MIN_IPHONEOS)' % len(info['platforms']))
    platform, minos = info['platforms'][0]
    if platform != PLATFORM_IOS:
        raise DylibError('dylib rejected: built for %s, not iOS devices'
                         % PLATFORM_NAMES.get(platform, 'platform %d' % platform))
    return {'install_name': info['id_names'][0], 'platform': 'iOS', 'minos': _version(minos)}


def preflight(data, path):
    """Read-only, candidate-specific eligibility check shared by macho-check and inject().

    Structural problems raise DylibError. Eligibility problems are listed in 'reasons'
    and make 'eligible' false. 'whole_padding_zero' is a diagnostic about the entire gap
    and is not part of eligibility; only the candidate insertion range must be zero.
    """
    info = analyze(data)
    new = command_bytes(path)
    name = path.rsplit('/', 1)[1]
    start = info['commands_end']
    stop = start + len(new)
    reasons = []
    if info['cryptid']:
        reasons.append('binary is encrypted (cryptid %d)' % info['cryptid'])
    conflicts = [dep for dep in info['dylibs']
                 if dep['name'] == path or dep['name'].rsplit('/', 1)[-1] == name]
    for dep in conflicts:
        reasons.append('binary already references %s (%s); repeated or conflicting '
                       'injection is rejected' % (dep['name'], dep['cmd']))
    fits = stop <= info['earliest_offset']
    if not fits:
        reasons.append('insufficient header padding: need %d bytes, %d available before %s'
                       % (len(new), info['padding'], info['earliest_content']))
    range_zero = not any(data[start:min(stop, len(data))])
    if not range_zero:
        reasons.append('header padding at %#x..%#x is not zero' % (start, stop))
    report = dict(info)
    report.update({
        'candidate_load_path': path,
        'candidate_command_size': len(new),
        'insertion_range': [start, stop],
        'capacity_ok': fits,
        'insertion_range_zero': range_zero,
        'conflicts': conflicts,
        'eligible': not reasons,
        'reasons': reasons,
    })
    return report


def inject(data, path):
    """Return ``data`` with one LC_LOAD_DYLIB for ``path`` appended to the command table.

    The file size, every existing command and every byte outside header bytes 16..23 and
    the new command's range stay identical. Uses preflight(); any ineligibility raises
    DylibError and nothing is produced.
    """
    check = preflight(data, path)
    if not check['eligible']:
        raise DylibError('; '.join(check['reasons']))
    new = command_bytes(path)
    start, stop = check['insertion_range']
    out = bytearray(data)
    struct.pack_into('<II', out, 16, check['ncmds'] + 1, check['sizeofcmds'] + len(new))
    out[start:stop] = new
    result = bytes(out)
    after = analyze(result)
    if (after['ncmds'] != check['ncmds'] + 1
            or after['earliest_offset'] != check['earliest_offset']
            or after['dylibs'][:-1] != check['dylibs'] or after['dylibs'][-1]['name'] != path):
        raise DylibError('post-insertion verification failed')
    return result


def changed_ranges(before, after):
    """Byte ranges [start, end) where two equal-length buffers differ."""
    if len(before) != len(after):
        raise DylibError('length changed')
    ranges, start = [], None
    for i, (a, b) in enumerate(zip(before, after)):
        if a != b and start is None:
            start = i
        elif a == b and start is not None:
            ranges.append((start, i))
            start = None
    if start is not None:
        ranges.append((start, len(before)))
    return ranges
