#!/usr/bin/env python3
"""Offline extraction of a Stage 4B.6.3A pose template (type-15 payload bytes 0x0..0xD).

Reads the gitignored Stage 4B.4.8 decoded capture, takes the hall JOINER (the sender of the
observed status-1 0x6201) and its first 0x6404 type-15 state reply, and writes only the 14 pose
bytes (f32 X, f32 Z, u16 heading, area 0xA, state 0xB, motion 0xC, flag 0xD) to a gitignored
file. This is the game-produced pose a freshly entered hunter reports (the hall entry spawn).
No identities, names, headers or other payload bytes are written. Never opens sockets. Output
paths are contained in the real multiplayer/local/ directory (shared with the hunter extractor).
"""
import argparse
import hashlib
import importlib.util
import json
import math
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
_spec = importlib.util.spec_from_file_location("extract_hunter_template", HERE / "extract_hunter_template.py")
_hunter = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_hunter)
contained_output = _hunter.contained_output

POSE = 14
PSP_STATUS = 0x9F
PAYLOAD = 4 + 20 + 2 + 18 + 2 + 12   # Prefix + header + descriptor + X length + PSP X header.
STATE_REPLY_BYTES = 74               # Complete PSP 0x6404 type-15 datagram.


def be16(raw, at):
    return (raw[at] << 8) | raw[at + 1]


def is_status1_announce(record, raw):
    return (record["key"] == "0x6201" and len(raw) == 206 and be16(raw, 8) == 182 and
            be16(raw, 24) == 18 and be16(raw, 44) == 0xA0 and raw[46 + PSP_STATUS] == 1)


def state_reply_pose(record, raw):
    """Pose bytes of a complete, well-formed PSP 0x6404 type-15 datagram, or None."""
    if record["key"] != "0x6404" or len(raw) != STATE_REPLY_BYTES:
        return None
    if raw[4] != 1 or raw[5] != 0x10 or be16(raw, 6) != 0x6404 or be16(raw, 8) != 50:
        return None
    if be16(raw, 24) != 18 or be16(raw, 44) != 28 or struct.unpack_from("<I", raw, 46)[0] != 15:
        return None
    return raw[PAYLOAD:PAYLOAD + POSE]


def validate_pose(pose):
    """Finite X/Z and the observed stationary entrance profile: area, state, motion, flag all 0."""
    if len(pose) != POSE:
        raise ValueError("pose must be 14 bytes")
    x, z = struct.unpack_from("<ff", pose, 0)
    if not (math.isfinite(x) and math.isfinite(z)):
        raise ValueError("pose X/Z must be finite")
    if any(pose[0xA:0xE]):
        raise ValueError("pose bytes 0xA..0xD must be 0 (stationary entrance profile)")
    if not any(pose):
        raise ValueError("pose is all zero")


def select_pose(packets):
    """First status-1 0x6201 joiner; its first type-15 reply AFTER that announcement and before the
    joiner's next 0x6201/0x6205 (same hall-entry lifecycle). Returns (pose, chronology)."""
    for a, p in enumerate(packets):
        raw = bytes.fromhex(p["hex"])
        if is_status1_announce(p["records"][0], raw):
            break
    else:
        raise ValueError("no observed status-1 0x6201 record")
    joiner = packets[a]["src"]
    announce_tx = packets[a]["records"][0]["txn"]
    for r in range(a + 1, len(packets)):
        q = packets[r]
        if q["src"] != joiner:
            continue
        record = q["records"][0]
        # A retransmission of the same announcement stays in the lifecycle; a new one or a departure ends it.
        if record["key"] == "0x6205" or (record["key"] == "0x6201" and record["txn"] != announce_tx):
            raise ValueError("joiner lifecycle ended before any type-15 reply")
        pose = state_reply_pose(record, bytes.fromhex(q["hex"]))
        if record["key"] == "0x6404" and record.get("x_type") == 15:
            if pose is None:
                raise ValueError("type-15 reply is not a complete 74-byte record")
            validate_pose(pose)
            return pose, {"announce_index": a, "announce_time": packets[a]["t"],
                          "reply_index": r, "reply_time": q["t"], "reply_delay_s": round(q["t"] - packets[a]["t"], 6)}
    raise ValueError("no type-15 reply from the joiner after its announcement")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoded", type=Path, help="local/stage4b48/decoded.json")
    parser.add_argument("output", type=Path, help="gitignored output, e.g. local/stage4b63/pose-template.bin")
    args = parser.parse_args()
    try:
        output = contained_output(args.output)
        provenance_path = contained_output(args.output.with_suffix(".provenance.json"))
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))
    packets = [p for p in json.loads(args.decoded.read_text())["packets"] if p.get("kind") == "udp"]
    try:
        pose, chronology = select_pose(packets)
    except ValueError as error:
        raise SystemExit(str(error))
    output.parent.mkdir(parents=True, exist_ok=True)
    output = contained_output(output)
    provenance_path = contained_output(provenance_path)
    output.write_bytes(pose)
    provenance = {
        "source": str(args.decoded.name),
        "source_sha256": hashlib.sha256(args.decoded.read_bytes()).hexdigest(),
        "selected": "first complete 0x6404 type-15 reply from the status-1 0x6201 joiner, after that announcement and within its hall-entry lifecycle",
        "chronology": chronology,
        "profile": "stationary entrance (0xA..0xD zero), finite X/Z",
        "pose_bytes": len(pose),
        "pose_sha256": hashlib.sha256(pose).hexdigest(),
        "excluded": "identities, descriptor, headers, payload bytes 0xE..0xF",
    }
    provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
    print(json.dumps(provenance, indent=2))


if __name__ == "__main__":
    main()
