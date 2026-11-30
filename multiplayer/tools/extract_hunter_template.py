#!/usr/bin/env python3
"""Offline extraction of a Stage 4B.6.1 hunter-data template (minidata 0x00..0x70).

Reads the gitignored Stage 4B.4.8 decoded capture (local/stage4b48/decoded.json), selects an
observed status-1 0x6201 participant record, and writes ONLY the game-owned character fields
0x00..0x70 (113 bytes) to a gitignored file. The save ID (0x71..0x78), descriptor (hunter name),
headers, identities, sequence and transaction are never written. Before writing, it checks that
every participant/minidata record from that sender carries the identical region (no transient
state). Never opens sockets. Output must stay under the ignored multiplayer/local/ tree.
"""
import argparse
import hashlib
import json
from pathlib import Path

TEMPLATE = 0x71                 # Game-owned fields 0x00..0x70; save ID starts at 0x71.
PSP_STATUS = 0x9F               # Lobby status byte in the PSP minidata object.
PARTICIPANT_MINIDATA = 4 + 20 + 2 + 18 + 2   # Prefix + header + descriptor + minidata length.
MINIDATA_ONLY = 4 + 20 + 2
LOCAL_ROOT = Path(__file__).resolve().parent.parent / "local"   # The repository's multiplayer/local.


def contained_output(path, root=LOCAL_ROOT):
    """Resolve path (following symbolic links and '..') and require it strictly inside root.

    The resolved root must itself be the real ignored directory. A final component that is an
    existing symbolic link is rejected outright, so the write cannot be redirected after the check.
    """
    real_root = Path(root).resolve(strict=True)
    candidate = Path(path)
    if not candidate.is_absolute():
        candidate = Path.cwd() / candidate
    if candidate.is_symlink():
        raise ValueError(f"refusing symbolic-link output: {path}")
    resolved = candidate.resolve(strict=False)
    if resolved == real_root or real_root not in resolved.parents:
        raise ValueError(f"refusing output outside {real_root}: {path}")
    return resolved


def minidata(packet):
    record = packet["records"][0]
    raw = bytes.fromhex(packet["hex"])
    if record["key"] in ("0x6201", "0x6202") and len(raw) == 206:
        return record["key"], raw[PARTICIPANT_MINIDATA:]
    if record["key"] == "0x6101" and len(raw) == 186:
        return record["key"], raw[MINIDATA_ONLY:]
    return None, None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("decoded", type=Path, help="local/stage4b48/decoded.json")
    parser.add_argument("output", type=Path, help="gitignored output, e.g. local/stage4b61/hunter-template.bin")
    args = parser.parse_args()
    try:
        output = contained_output(args.output)
        provenance_path = contained_output(args.output.with_suffix(".provenance.json"))
    except (ValueError, OSError) as error:
        raise SystemExit(str(error))
    packets = [p for p in json.loads(args.decoded.read_text())["packets"] if p.get("kind") == "udp"]
    announces = []
    for p in packets:
        key, md = minidata(p)
        if key == "0x6201" and md[PSP_STATUS] == 1:
            announces.append((p, md))
    if not announces:
        raise SystemExit("no observed status-1 0x6201 record")
    sender = announces[0][0]["src"]
    region = announces[0][1][:TEMPLATE]
    checked = 0
    for p in packets:
        if p["src"] != sender:
            continue
        key, md = minidata(p)
        if key is None:
            continue
        if md[:TEMPLATE] != region:
            raise SystemExit("game-owned region differs between records of the selected sender; not a stable template")
        checked += 1
    if any(region[0x19:0x1C]):
        raise SystemExit("unexpected nonzero builder gap 0x19..0x1B")
    output.parent.mkdir(parents=True, exist_ok=True)
    # Re-check after creating parents (a parent could have been a dangling link), then write.
    output = contained_output(output)
    provenance_path = contained_output(provenance_path)
    output.write_bytes(region)
    provenance = {
        "source": str(args.decoded.name),
        "source_sha256": hashlib.sha256(args.decoded.read_bytes()).hexdigest(),
        "selected": "first observed status-1 0x6201",
        "records_checked_identical": checked,
        "template_bytes": len(region),
        "template_sha256": hashlib.sha256(region).hexdigest(),
        "excluded": "save ID 0x71..0x78, descriptor, headers, identities, sequence, transaction",
    }
    provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
    print(json.dumps(provenance, indent=2))


if __name__ == "__main__":
    main()
