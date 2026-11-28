#!/usr/bin/env python3
"""Offline extraction of logged PDP bytes into a gitignored, lossless corpus.

This research utility never opens sockets or changes game/codec implementation.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


def digest(data):
    return hashlib.sha256(data).hexdigest()


def extract(data):
    records = []
    for line_number, line in enumerate(data.decode("utf-8").splitlines(), 1):
        match = re.fullmatch(r"\[(\d+)ms\] pdp packet=(\d+) (.*)", line)
        if not match:
            continue
        timestamp, ordinal = map(int, match.group(1, 2))
        if ordinal != len(records) + 1:
            raise ValueError("noncontiguous original packet order")
        fields = dict(re.findall(r"(\w+)=([^ ]*)", match[3]))
        raw = bytes.fromhex(fields["raw_hex"])
        length = int(fields["datagram_length"])
        if length != len(raw) or length != int(fields["captured_bytes"]) or length != int(fields["received_prefix"]):
            raise ValueError(f"packet {ordinal}: recorded/decoded length mismatch")
        if fields["raw_complete"] != "1" or fields["os_truncated"] != "0":
            raise ValueError(f"packet {ordinal}: incomplete capture cannot form a complete corpus record")
        if len(raw) < 24 or int.from_bytes(raw[8:10], "big") != len(raw) - 24:
            raise ValueError(f"packet {ordinal}: incompatible PSP lobby boundary")
        if records and timestamp < records[-1]["receive_ms"]:
            raise ValueError("receive clock reversed")
        records.append({"packet": ordinal, "source_line": line_number, "receive_ms": timestamp,
                        "relative_ms": timestamp - (records[0]["receive_ms"] if records else timestamp),
                        "metadata": fields, "sha256": digest(raw), "body_sha256": digest(raw[24:]),
                        "layout": {"family": raw[4], "kind": raw[5], "key": f"0x{int.from_bytes(raw[6:8], 'big'):04x}",
                                   "sequence_be32": int.from_bytes(raw[:4], "big"), "body_length": len(raw) - 24,
                                   "transaction_be16": int.from_bytes(raw[10:12], "big"), "status_be16": int.from_bytes(raw[12:14], "big"),
                                   "destination_mac": raw[14:20].hex(), "repeat": raw[20], "unassigned": raw[21], "sentinel": raw[22:24].hex()},
                        "file": f"packet-{ordinal:03d}.bin"})
    if not records:
        raise ValueError("no packet observations found")
    return records


def write_exact(path, data):
    if path.exists():
        if path.read_bytes() != data:
            raise ValueError(f"refusing to overwrite a differing research artifact: {path}")
    else:
        path.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("--ppsspp-log", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    output = args.output.resolve()
    if not output.is_relative_to(repo):
        parser.error("corpus output must be in this repository's gitignored research area")
    if subprocess.run(["git", "check-ignore", "--quiet", "--", str(output)], cwd=repo, check=False).returncode != 0:
        parser.error("corpus output must be gitignored")
    capture, remote = args.capture.read_bytes(), args.ppsspp_log.read_bytes()
    records = extract(capture)
    corpus = {"format": "mhnet-pdp-corpus-v1", "clock": "MHNet monotonic receive observation; never synchronized to PPSSPP logs",
              "sources": [{"name": p.name, "bytes": len(data), "sha256": digest(data)}
                          for p, data in ((args.capture, capture), (args.ppsspp_log, remote))], "packets": records}
    output.mkdir(parents=True, exist_ok=True)
    for record in records:
        write_exact(output / record["file"], bytes.fromhex(record["metadata"]["raw_hex"]))
    write_exact(output / "corpus.json", (json.dumps(corpus, indent=2) + "\n").encode())
    print(f"Extracted {len(records)} packets / {sum(len(bytes.fromhex(r['metadata']['raw_hex'])) for r in records)} bytes to ignored {output.relative_to(repo)}")
    print("corpus.json SHA-256:", digest((output / "corpus.json").read_bytes()))


if __name__ == "__main__":
    main()
