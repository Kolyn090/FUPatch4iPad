#!/usr/bin/env python3
"""Offline checks for extract_movement_template (SYNTHETIC packets only; no game data).

Run: python3 -I multiplayer/tools/test_extract_movement_template.py
"""
import importlib.util
import math
import struct
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("extract_movement_template", HERE / "extract_movement_template.py")
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)
JOINER, MEMBER = "10.0.0.2", "10.0.0.1"
SPAWN = (100.0, 500.0, 0x8000)   # Invented spawn pose (heading 180 deg = -Z direction).


def header(key, body, family=2, txn=1, dest=b"\xff" * 6, repeat=2):
    return bytes(4) + bytes([family, 0x10]) + struct.pack(">HHHH", key, body, txn, 0) + dest + bytes([repeat, 0, 0xff, 0xff])


def packet(src, t, raw, key, **extra):
    record = {"key": key, "txn": extra.pop("txn", 1)}; record.update(extra)
    return {"src": src, "t": t, "hex": raw.hex(), "records": [record]}


def announce(t=1.0):
    md = bytearray(0xA0); md[0x9F] = 1
    raw = header(0x6201, 182) + struct.pack(">H", 18) + bytes(18) + struct.pack(">H", 0xA0) + bytes(md)
    return packet(JOINER, t, raw, "0x6201")


def reply(t=2.0):
    pose = struct.pack("<ffH", SPAWN[0], SPAWN[1], SPAWN[2]) + bytes(4)
    raw = header(0x6404, 50, family=1, repeat=0) + struct.pack(">H", 18) + bytes(18) + struct.pack(">H", 28) + struct.pack("<I", 15) + bytes(8) + pose + bytes(2)
    return packet(JOINER, t, raw, "0x6404", x_type=15, txn=9)


def move(t, x, z, h, motion, state=0, src=JOINER, truncate=False):
    payload = struct.pack("<ffH", x, z, h) + bytes([0, state, motion, 0]) + bytes(2)
    raw = header(0x6402, 50, family=1, repeat=0) + struct.pack(">H", 18) + bytes(18) + struct.pack(">H", 28) + struct.pack("<I", 10) + b"\xff" * 6 + bytes(2) + payload
    return packet(src, t, raw[:-1] if truncate else raw, "0x6402", x_type=10, txn=10)


def departure(t):
    return packet(JOINER, t, header(0x6205, 0, repeat=0), "0x6205")


def walk(t0=3.0, gap=0.667, steps=((100.0, 420.0, 0x8000, 1), (100.0, 320.0, 0x8000, 1), (100.0, 220.0, 0x8000, 0), (100.0, 219.0, 0x8000, 0)), tail=True):
    out = [move(t0, *SPAWN, 0)]
    t = t0
    for x, z, h, mo in steps:
        t += gap; out.append(move(t, x, z, h, mo))
    if tail:
        t += gap; out.append(move(t, *steps[-1][:3], steps[-1][3]))   # Repeat: settled.
    return out


class Movement(unittest.TestCase):
    def run_path(self, packets):
        return M.select_path(packets)

    def test_valid_walk(self):
        samples, chron = self.run_path([announce(), reply()] + walk())
        self.assertEqual(len(samples), 4)
        self.assertEqual([s[4] for s in samples], [1, 1, 0, 0])
        self.assertEqual(len(M.encode(samples)), 48)
        self.assertEqual(chron["samples"], 4)

    def test_walk_before_reply_ignored(self):
        early = walk(t0=0.1)
        with self.assertRaises(ValueError):
            self.run_path([early[0], early[1], announce(), reply()])

    def test_member_samples_ignored(self):
        member = [move(3.0, *SPAWN, 0, src=MEMBER), move(3.6, 100.0, 420.0, 0x8000, 1, src=MEMBER)]
        with self.assertRaises(ValueError):
            self.run_path([announce(), reply()] + member)

    def test_walk_not_from_spawn_rejected(self):
        packets = [announce(), reply(), move(3.0, 150.0, 500.0, 0x8000, 0), move(3.7, 150.0, 420.0, 0x8000, 1), move(4.3, 150.0, 400.0, 0x8000, 0)]
        with self.assertRaises(ValueError):
            self.run_path(packets)

    def test_after_departure_rejected(self):
        with self.assertRaises(ValueError):
            self.run_path([announce(), reply(), departure(2.5)] + walk())

    def test_invalid_fields(self):
        for steps in (((100.0, 420.0, 0x8000, 2), (100.0, 400.0, 0x8000, 0)),            # Running motion.
                      ((100.0, math.nan, 0x8000, 1), (100.0, 400.0, 0x8000, 0)),         # Non-finite.
                      ((100.0, 420.0, 0x8000, 1), (100.0, 280.0, 0x8000, 0)),            # Step 140 > 118.
                      ((100.0, 420.0, 0x0000, 1), (100.0, 320.0, 0x0000, 0)),            # Heading 0 deg vs -Z travel.
                      ((100.0, 420.0, 0x8000, 1), (100.0, 400.0, 0x7000, 0)),            # Standing turns.
                      ((100.0, 420.0, 0x8000, 1), (100.0, 400.0, 0x8000, 0), (100.0, 380.0, 0x8000, 1), (100.0, 370.0, 0x8000, 0))):  # Walk after stop.
            with self.assertRaises(ValueError, msg=str(steps)):
                self.run_path([announce(), reply()] + walk(steps=steps))

    def test_state_must_be_zero(self):
        packets = [announce(), reply(), move(3.0, *SPAWN, 0), move(3.7, 100.0, 420.0, 0x8000, 1, state=6), move(4.3, 100.0, 400.0, 0x8000, 0), move(5.0, 100.0, 400.0, 0x8000, 0)]
        with self.assertRaises(ValueError):
            self.run_path(packets)

    def test_missing_final_standing(self):
        packets = [announce(), reply()] + walk(steps=((100.0, 420.0, 0x8000, 1), (100.0, 320.0, 0x8000, 1)), tail=False) + [departure(9.0)]
        with self.assertRaises(ValueError):
            self.run_path(packets)

    def test_discontinuity(self):
        with self.assertRaises(ValueError):
            self.run_path([announce(), reply()] + walk(gap=1.5))

    def test_too_many_samples(self):
        steps = tuple((100.0, 420.0 - 30.0 * n, 0x8000, 1) for n in range(6)) + ((100.0, 250.0, 0x8000, 0),)
        with self.assertRaises(ValueError):
            self.run_path([announce(), reply()] + walk(steps=steps))

    def test_spawn_sample_must_stand(self):
        packets = [announce(), reply(), move(3.0, *SPAWN, 1)] + walk()[1:]
        with self.assertRaises(ValueError):
            self.run_path(packets)

    def test_spawn_gap_too_large(self):
        packets = [announce(), reply(), move(3.0, *SPAWN, 0)] + [dict(p, t=p["t"] + 1.0) for p in walk(t0=3.0)[1:]]
        with self.assertRaises(ValueError):
            self.run_path(packets)

    def test_non_increasing_time(self):
        packets = [announce(), reply()] + walk()
        packets[4] = dict(packets[4], t=packets[3]["t"])          # Second walking sample at the same time.
        with self.assertRaises(ValueError):
            self.run_path(packets)

    def test_settling_repeat_must_stand(self):
        packets = [announce(), reply()] + walk(tail=False) + [move(6.3, 100.0, 219.0, 0x8000, 1)]
        with self.assertRaises(ValueError):
            self.run_path(packets)

    def test_walk_must_settle(self):
        with self.assertRaises(ValueError):
            self.run_path([announce(), reply()] + walk(tail=False))

    def test_incomplete_record(self):
        packets = [announce(), reply(), move(3.0, *SPAWN, 0), move(3.7, 100.0, 420.0, 0x8000, 1, truncate=True)]
        with self.assertRaises(ValueError):
            self.run_path(packets)


if __name__ == "__main__":
    unittest.main(verbosity=2)
