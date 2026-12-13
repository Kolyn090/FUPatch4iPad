#!/usr/bin/env python3
"""Verify the owner-approved, prebuilt Phase 19 Pages distribution."""
import hashlib
from pathlib import Path
import re

EXPECTED = {'index.html': '4cf39a0f762f57581c5de3967efc6d23cedd6392f49c849ca1d42015db759d29', 'assets/index-IodoHtA3.js': 'eed966b7db36c6bf5a572034daa8c9559a5711a52df66a94fa127d72f053adfa', 'assets/index-veyJ59Jg.css': '2564c516bf3a69383219f337a93cacdd162eeab6387aa5fede4b3107d32970bb', 'assets/libmhnet_native-Cy9EWgE8.dylib': '2932e9eed64970be6a43d4c2bac355cee4b86361826ef4c2b864b86265a59037', 'assets/mhnet-official-servers-BRo3bc3v.json': '7c12f2ec3c4451693d385453f531fa9986e8689067c81a5530ba08a4c1e81512'}

def verify():
    web = Path(__file__).resolve().parents[1] / 'mhfu_patch/web'
    paths = list(web.rglob('*'))
    if any(p.is_symlink() for p in paths):
        raise ValueError('symlinks are not permitted in the distribution')
    actual = {p.relative_to(web).as_posix() for p in paths if p.is_file()}
    if actual != set(EXPECTED):
        raise ValueError('unexpected/missing distribution files: ' + repr(actual ^ set(EXPECTED)))
    for name, digest in EXPECTED.items():
        if hashlib.sha256((web / name).read_bytes()).hexdigest() != digest:
            raise ValueError('asset hash mismatch: ' + name)
    html = (web / 'index.html').read_text()
    refs = re.findall(r'(?:src|href)=["\']([^"\']+)["\']', html)
    if set(refs) != {'./assets/index-IodoHtA3.js', './assets/index-veyJ59Jg.css'}:
        raise ValueError('unexpected HTML asset references')
    print('PASS: five approved Phase 19 files; exact asset hashes and HTML references')

if __name__ == '__main__':
    verify()
