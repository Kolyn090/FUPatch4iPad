#!/usr/bin/env python3
"""Offline extraction of a Stage 4B.6.4A movement template (an observed joiner walk).

Uses the same joiner and hall-entry lifecycle as the pose template (first status-1 0x6201 and its
first type-15 reply). After that reply it scans the joiner's complete 0x6402 type-10 records in
order and takes the first walk that leaves the spawn pose: consecutive motion-1 samples followed by
motion-0 samples until the standing position repeats. Only the movement fields are written, 12 bytes per
sample: f32 X, f32 Z, u16 heading, u8 state, u8 motion (little endian). No identities, names,
headers, prefixes or transactions. Never opens sockets; output contained in multiplayer/local/.
"""
import argparse
import hashlib
import importlib.util
import json
import math
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent


def _load(name):
    spec = importlib.util.spec_from_file_location(name, HERE / f"{name}.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


_pose = _load("extract_pose_template")
contained_output = _pose.contained_output

SAMPLE = 12
MAX_SAMPLES = 6           # Diagnostic bound on the path length.
MAX_STEP = 118.0          # Largest observed walking step in 4B.4.8 was 117.7 units per sample.
MAX_HEADING_DEG = 45.0    # Diagnostic restriction: a forward walk (selected segment deviates <= 13 deg).
MAX_GAP_S = 1.1           # Observed type-10 cadence 0.52..1.04 s; a larger gap is a discontinuity.
PAYLOAD = _pose.PAYLOAD


def be16(raw, at):
    return (raw[at] << 8) | raw[at + 1]


def movement_sample(record, raw):
    """(x, z, heading, state, motion) of a complete PSP 0x6402 type-10 broadcast, or None."""
    if record.get("key") != "0x6402" or record.get("x_type") != 10 or len(raw) != 74:
        return None
    if raw[4] != 1 or raw[5] != 0x10 or be16(raw, 6) != 0x6402 or be16(raw, 8) != 50 or raw[14:20] != b"\xff" * 6:
        return None
    if be16(raw, 24) != 18 or be16(raw, 44) != 28 or struct.unpack_from("<I", raw, 46)[0] != 10 or raw[50:56] != b"\xff" * 6:
        return None
    x, z, heading = struct.unpack_from("<ffH", raw, PAYLOAD)
    return (x, z, heading, raw[PAYLOAD + 0xB], raw[PAYLOAD + 0xC])


def heading_deg(h):
    return h * 360.0 / 65536.0


def angle(a, b):
    return abs((a - b + 180.0) % 360.0 - 180.0)


def validate(samples, spawn):
    """Raise ValueError unless the path is a bounded forward walk from spawn ending standing."""
    if not 2 <= len(samples) <= MAX_SAMPLES:
        raise ValueError("path must have 2..6 samples")
    previous = spawn
    stopped = False
    for n, (x, z, h, state, motion) in enumerate(samples):
        if not (math.isfinite(x) and math.isfinite(z)):
            raise ValueError("non-finite coordinate")
        if state != 0 or motion not in (0, 1):
            raise ValueError("only state 0 with motion 0 (standing) or 1 (walking) is supported")
        if motion == 1 and stopped:
            raise ValueError("walking after standing is not supported")
        stopped = stopped or motion == 0
        if math.hypot(x - previous[0], z - previous[1]) > MAX_STEP:
            raise ValueError("step exceeds the largest observed walking step")
        if motion == 0 and n > 0 and h != samples[n - 1][2]:
            raise ValueError("standing samples must keep the previous heading")
        if motion == 1 and n + 1 < len(samples):
            dx, dz = samples[n + 1][0] - x, samples[n + 1][1] - z
            if math.hypot(dx, dz) > 1.0 and angle(heading_deg(h), math.degrees(math.atan2(dx, dz))) > MAX_HEADING_DEG:
                raise ValueError("walking heading inconsistent with the trajectory")
        previous = (x, z)
    if samples[0][4] != 1 or samples[-1][4] != 0:
        raise ValueError("path must start walking and end with a standing sample")


def select_path(packets):
    """Returns (samples, chronology) for the joiner's first walk out of the spawn pose."""
    pose, chronology = _pose.select_pose(packets)
    spawn = struct.unpack_from("<ffH", pose, 0)
    a, r = chronology["announce_index"], chronology["reply_index"]
    joiner = packets[a]["src"]
    announce_tx = packets[a]["records"][0]["txn"]
    entries = []      # (index, time, sample) of the joiner's type-10 records within the lifecycle.
    for i in range(r + 1, len(packets)):
        p = packets[i]
        if p["src"] != joiner:
            continue
        record = p["records"][0]
        if record["key"] == "0x6205" or (record["key"] == "0x6201" and record["txn"] != announce_tx):
            break
        if record.get("x_type") == 10 and record["key"] == "0x6402":
            sample = movement_sample(record, bytes.fromhex(p["hex"]))
            if sample is None:
                raise ValueError("incomplete or malformed type-10 record from the joiner")
            entries.append((i, p["t"], sample))
    for k in range(1, len(entries)):
        before, first = entries[k - 1][2], entries[k][2]
        if (before[0], before[1], before[2]) != spawn or first[4] != 1:
            continue
        # The preceding sample must be the spawn pose standing (state 0, motion 0), shortly before.
        if before[3] != 0 or before[4] != 0:
            raise ValueError("sample before the walk is not a standing spawn sample")
        gap = entries[k][1] - entries[k - 1][1]
        if not 0 < gap <= MAX_GAP_S:
            raise ValueError("spawn sample and first walking sample are not consecutive")
        path, last_t = [first], entries[k][1]
        for _, t, s in entries[k + 1:]:
            if not 0 < t - last_t <= MAX_GAP_S:
                raise ValueError("discontinuity or non-increasing time in the joiner's type-10 samples")
            last_t = t
            # Settled: standing, and the next sample repeats it with the same standing profile.
            if path[-1][4] == 0 and (s[0], s[1], s[2]) == (path[-1][0], path[-1][1], path[-1][2]):
                if s[3] != 0 or s[4] != 0:
                    raise ValueError("settling repeat does not have the standing profile")
                break
            path.append(s)
            if len(path) > MAX_SAMPLES:
                raise ValueError("walk exceeds the maximum sample count")
        else:
            raise ValueError("walk does not settle (no repeated standing sample) within the lifecycle")
        validate(path, spawn)
        chronology.update({"walk_first_index": entries[k][0], "walk_first_time": entries[k][1],
                           "walk_last_index": entries[k + len(path) - 1][0], "walk_last_time": entries[k + len(path) - 1][1],
                           "samples": len(path)})
        return path, chronology
    raise ValueError("no walk leaving the spawn pose within the joiner's lifecycle")


def encode(samples):
    return b"".join(struct.pack("<ffHBB", x, z, h, state, motion) for x, z, h, state, motion in samples)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoded", type=Path, help="local/stage4b48/decoded.json")
    parser.add_argument("output", type=Path, help="gitignored output, e.g. local/stage4b64/movement-template.bin")
    args = parser.parse_args()
    try:
        output = contained_output(args.output)
        provenance_path = contained_output(args.output.with_suffix(".provenance.json"))
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))
    packets = [p for p in json.loads(args.decoded.read_text())["packets"] if p.get("kind") == "udp"]
    try:
        samples, chronology = select_path(packets)
    except ValueError as error:
        raise SystemExit(str(error))
    data = encode(samples)
    output.parent.mkdir(parents=True, exist_ok=True)
    output = contained_output(output)
    provenance_path = contained_output(provenance_path)
    output.write_bytes(data)
    provenance = {
        "source": str(args.decoded.name),
        "source_sha256": hashlib.sha256(args.decoded.read_bytes()).hexdigest(),
        "selected": "joiner's first walk out of the spawn pose after its first type-15 reply, same hall-entry lifecycle",
        "chronology": chronology,
        "format": "12 bytes per sample: f32 X, f32 Z, u16 heading, u8 state, u8 motion (LE)",
        "limits": {"max_samples": MAX_SAMPLES, "max_step": MAX_STEP, "max_heading_deg": MAX_HEADING_DEG, "max_gap_s": MAX_GAP_S},
        "template_bytes": len(data),
        "template_sha256": hashlib.sha256(data).hexdigest(),
        "excluded": "identities, descriptor, headers, prefixes, transactions, payload bytes 0xA/0xD/0xE/0xF",
    }
    provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
    print(json.dumps(provenance, indent=2))


if __name__ == "__main__":
    main()
