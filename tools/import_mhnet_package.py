#!/usr/bin/env python3
"""Install a binary package locally; never publishes or accesses private source."""
import argparse
from pathlib import Path
import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from mhfu_patch.mhnet_package import import_package, PackageError
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--package', required=True, type=Path)
p.add_argument('--sha256', required=True)
p.add_argument('--root', type=Path, default=Path(__file__).resolve().parents[1])
a = p.parse_args()
try:
    print(import_package(a.root, a.package, a.sha256))
except (OSError, ValueError) as exc:
    p.exit(2, str(exc) + '\n')
