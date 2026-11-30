#!/usr/bin/env python3
"""Offline checks for extract_pose_template.select_pose (SYNTHETIC packets only; no game data).

Run: python3 -I multiplayer/tools/test_extract_pose_template.py
"""
import importlib.util
import struct
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("extract_pose_template", HERE / "extract_pose_template.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)
JOINER, MEMBER = "10.0.0.2", "10.0.0.1"


def header(key, body, family=2, txn=1):
    return bytes(4) + bytes([family, 0x10]) + struct.pack(">HHHH", key, body, txn, 0) + b"\xff" * 6 + bytes([2, 0, 0xff, 0xff])


def announce(status=1, txn=1):
    md = bytearray(0xA0); md[0x9F] = status
    raw = header(0x6201, 182, txn=txn) + struct.pack(">H", 18) + bytes(18) + struct.pack(">H", 0xA0) + bytes(md)
    return {"src": JOINER, "t": 1.0, "hex": raw.hex(), "records": [{"key": "0x6201", "txn": txn}]}


def reply(src=JOINER, t=2.0, x=1.5, tail=bytes(4), length_ok=True):
    pose = struct.pack("<ffH", x, 2.5, 0x8000) + tail
    raw = header(0x6404, 50, family=1) + struct.pack(">H", 18) + bytes(18) + struct.pack(">H", 28) + struct.pack("<I", 15) + bytes(8) + pose + bytes(2)
    if not length_ok:
        raw = raw[:-1]
    return {"src": src, "t": t, "hex": raw.hex(), "records": [{"key": "0x6404", "x_type": 15, "txn": 9}]}


def departure(t=3.0):
    return {"src": JOINER, "t": t, "hex": header(0x6205, 0).hex(), "records": [{"key": "0x6205", "txn": 5}]}


class Chronology(unittest.TestCase):
    def test_reply_after_announcement_selected(self):
        early = reply(t=0.5, x=9.0)                       # Before the announcement: must be ignored.
        pose, chron = MODULE.select_pose([early, announce(), reply(t=2.0, x=1.5)])
        self.assertEqual(struct.unpack_from("<f", pose, 0)[0], 1.5)
        self.assertEqual((chron["announce_index"], chron["reply_index"]), (1, 2))

    def test_retransmitted_announcement_stays_in_lifecycle(self):
        pose, chron = MODULE.select_pose([announce(), announce(), reply()])
        self.assertEqual(chron["reply_index"], 2)

    def test_member_reply_ignored(self):
        with self.assertRaises(ValueError):
            MODULE.select_pose([announce(), reply(src=MEMBER)])

    def test_reply_after_departure_rejected(self):
        with self.assertRaises(ValueError):
            MODULE.select_pose([announce(), departure(), reply(t=4.0)])

    def test_new_announcement_ends_lifecycle(self):
        with self.assertRaises(ValueError):
            MODULE.select_pose([announce(), announce(txn=7), reply()])

    def test_status2_announcement_not_selected(self):
        with self.assertRaises(ValueError):
            MODULE.select_pose([announce(status=2), reply()])

    def test_incomplete_reply_rejected(self):
        with self.assertRaises(ValueError):
            MODULE.select_pose([announce(), reply(length_ok=False)])

    def test_non_stationary_profile_rejected(self):
        for tail in (bytes([1, 0, 0, 0]), bytes([0, 1, 0, 0]), bytes([0, 0, 1, 0]), bytes([0, 0, 0, 1])):
            with self.assertRaises(ValueError):
                MODULE.select_pose([announce(), reply(tail=tail)])

    def test_non_finite_rejected(self):
        for x in (float("inf"), float("nan")):
            with self.assertRaises(ValueError):
                MODULE.select_pose([announce(), reply(x=x)])


if __name__ == "__main__":
    unittest.main(verbosity=2)
