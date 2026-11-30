#!/usr/bin/env python3
"""Offline checks for extract_hunter_template.contained_output (no sockets, no game data).

Run from anywhere: python3 -I multiplayer/tools/test_extract_hunter_template.py
Creates and removes a scratch directory under multiplayer/local/ only.
"""
import importlib.util
import os
import shutil
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
SPEC = importlib.util.spec_from_file_location("extract_hunter_template", HERE / "extract_hunter_template.py")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class Containment(unittest.TestCase):
    def setUp(self):
        self.root = MODULE.LOCAL_ROOT
        self.root.mkdir(exist_ok=True)
        self.scratch = Path(tempfile.mkdtemp(prefix="containment-test-", dir=self.root))
        self.outside = Path(tempfile.mkdtemp(prefix="mhnet-outside-"))

    def tearDown(self):
        shutil.rmtree(self.scratch)
        shutil.rmtree(self.outside)

    def test_inside_accepted(self):
        path = self.scratch / "nested" / "template.bin"
        self.assertEqual(MODULE.contained_output(path), path.resolve())

    def test_relative_inside_accepted(self):
        previous = os.getcwd()
        try:
            os.chdir(self.scratch)
            self.assertEqual(MODULE.contained_output("t.bin"), (self.scratch / "t.bin").resolve())
        finally:
            os.chdir(previous)

    def test_parent_traversal_rejected(self):
        for path in (self.scratch / ".." / ".." / "escape.bin", self.root / ".." / "docs" / "x.bin"):
            with self.assertRaises(ValueError):
                MODULE.contained_output(path)

    def test_root_itself_and_outside_rejected(self):
        for path in (self.root, self.outside / "t.bin", Path("/tmp/t.bin")):
            with self.assertRaises(ValueError):
                MODULE.contained_output(path)

    def test_symlinked_directory_escape_rejected(self):
        link = self.scratch / "link"
        link.symlink_to(self.outside, target_is_directory=True)
        with self.assertRaises(ValueError):
            MODULE.contained_output(link / "t.bin")

    def test_symlinked_file_rejected(self):
        inside_target = self.scratch / "real.bin"
        inside_target.write_bytes(b"")
        for target in (self.outside / "t.bin", inside_target):
            link = self.scratch / f"file-link-{target.parent.name}"
            link.symlink_to(target)
            with self.assertRaises(ValueError):
                MODULE.contained_output(link)

    def test_dangling_symlink_rejected(self):
        link = self.scratch / "dangling.bin"
        link.symlink_to(self.outside / "missing" / "t.bin")
        with self.assertRaises(ValueError):
            MODULE.contained_output(link)


if __name__ == "__main__":
    unittest.main(verbosity=2)
