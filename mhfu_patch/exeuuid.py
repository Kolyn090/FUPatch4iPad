"""Optional replacement of the main executable's build UUID (LC_UUID).

Stage 4C.2.4C, experimental and opt-in (``patch --executable-uuid``). Nothing here runs on the
default patch path or for any profile. Apple's TN3178 explains that some OS subsystems
(including the network subsystem) identify an app by its main executable UUID, so two apps
with different bundle IDs and the same executable UUID can affect each other. This module
changes only the 16-byte ``uuid`` field of the single LC_UUID command of a thin arm64
MH_EXECUTE slice; every other byte is kept. Apple provides no tool for this; the app must be
re-signed afterwards (the signature covers the UUID), as for every patcher output.

Every structural doubt is an error (``UuidError``); there is no partial result.
"""
import re
import struct
import uuid

from . import dylib

UUID_TEXT_RE = re.compile(r'[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}')
DERIVE = 'derive'


class UuidError(ValueError):
    pass


def parse_request(value):
    """'derive' or an explicit canonical RFC 4122 UUID. Returns DERIVE or uuid.UUID."""
    if value == DERIVE:
        return DERIVE
    if not isinstance(value, str) or not UUID_TEXT_RE.fullmatch(value):
        raise UuidError('invalid executable UUID %r (expected "derive" or 8-4-4-4-12 hex)' % (value,))
    u = uuid.UUID(value)
    if u.int == 0 or u.variant != uuid.RFC_4122:
        raise UuidError('executable UUID %s is nil or not an RFC 4122 UUID' % u)
    return u


def derive(original, bundle_id):
    """Deterministic name-based UUID (RFC 4122 version 5): namespace = original executable
    UUID, name = the build's bundle identifier."""
    if not bundle_id:
        raise UuidError('deriving an executable UUID needs an explicit bundle identifier')
    return uuid.uuid5(original, bundle_id)


def locate(slice_bytes):
    """Validate the slice and return (offset of the 16 uuid bytes, current uuid.UUID).

    Requires a structurally valid thin little-endian arm64 MH_EXECUTE (the same strict layout
    checks used for dylib injection) with exactly one LC_UUID of size 24 inside the
    load-command table.
    """
    try:
        dylib.analyze(slice_bytes, dylib.MH_EXECUTE)
    except dylib.DylibError as exc:
        raise UuidError('unsupported executable: %s' % exc)
    ncmds, sizeofcmds = struct.unpack_from('<II', slice_bytes, 16)
    end = dylib.HEADER_SIZE + sizeofcmds
    off = dylib.HEADER_SIZE
    found = []
    for _ in range(ncmds):
        cmd, size = struct.unpack_from('<II', slice_bytes, off)
        if cmd == dylib.LC_UUID:
            if size != 24:
                raise UuidError('LC_UUID has size %d, expected 24' % size)
            found.append(off + 8)
        off += size
    if off != end:
        raise UuidError('load commands do not end at sizeofcmds')
    if len(found) != 1:
        raise UuidError('expected exactly one LC_UUID, found %d' % len(found))
    at = found[0]
    return at, uuid.UUID(bytes=bytes(slice_bytes[at:at + 16]))


def apply(slice_bytes, new_uuid, protected=()):
    """Return (new slice, report). `protected` is a list of (offset, length) ranges, for
    example the binary patch steps, that the uuid field must not overlap."""
    at, old = locate(slice_bytes)
    if new_uuid == old:
        raise UuidError('new executable UUID equals the current one (%s)' % str(old).upper())
    if new_uuid.int == 0 or new_uuid.variant != uuid.RFC_4122:
        raise UuidError('executable UUID %s is nil or not an RFC 4122 UUID' % new_uuid)
    for start, length in protected:
        if start < at + 16 and start + length > at:
            raise UuidError('LC_UUID field overlaps a protected range at %#x' % start)
    out = bytearray(slice_bytes)
    out[at:at + 16] = new_uuid.bytes
    # Re-validate: the structure is unchanged and the field now reads back as requested.
    at2, back = locate(bytes(out))
    if at2 != at or back != new_uuid:
        raise UuidError('LC_UUID did not read back as written')
    return bytes(out), {'offset': at, 'old': str(old).upper(), 'new': str(new_uuid).upper()}
