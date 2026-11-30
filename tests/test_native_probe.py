"""Stage 4C.1B logging-only probe: host fixture tests and iOS build check (macOS + Xcode only)."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

from tests.common import ROOT
from mhfu_patch import dylib

PROBE = os.path.join(ROOT, 'multiplayer', 'native', 'probe')


def _have_xcrun(sdk=None):
    if sys.platform != 'darwin' or not shutil.which('xcrun'):
        return False
    args = ['xcrun'] + (['--sdk', sdk] if sdk else []) + ['--show-sdk-path']
    return subprocess.run(args, capture_output=True).returncode == 0


@unittest.skipUnless(_have_xcrun(), 'needs macOS with Xcode command-line tools')
class ProbeHostTest(unittest.TestCase):
    def test_host_fixtures(self):
        cp = subprocess.run([os.path.join(PROBE, 'run_host_tests.sh')], capture_output=True,
                            text=True, timeout=600)
        self.assertEqual(cp.returncode, 0, cp.stdout + cp.stderr)
        self.assertIn('log_host_test: OK', cp.stdout)
        self.assertIn('probe_host_test: OK', cp.stdout)


@unittest.skipUnless(_have_xcrun('iphoneos'), 'needs the Xcode iPhoneOS SDK')
class ProbeIosBuildTest(unittest.TestCase):
    def test_build_is_injectable_ios_device_dylib(self):
        with tempfile.TemporaryDirectory() as out:
            cp = subprocess.run([os.path.join(PROBE, 'build_ios.sh'), out], capture_output=True,
                                text=True, timeout=600)
            self.assertEqual(cp.returncode, 0, cp.stdout + cp.stderr)
            with open(os.path.join(out, 'libmhnet_probe.dylib'), 'rb') as fh:
                data = fh.read()
            self.assertEqual(dylib.validate_dylib(data), {
                'install_name': '@executable_path/Frameworks/libmhnet_probe.dylib',
                'platform': 'iOS', 'minos': '12.0.0'})
            nm = subprocess.run(['xcrun', 'nm', '-gU', os.path.join(out, 'libmhnet_probe.dylib')],
                                capture_output=True, text=True)
            self.assertEqual(nm.stdout.strip(), '')          # Exports nothing.
            undefined = subprocess.run(['xcrun', 'nm', '-u', os.path.join(out, 'libmhnet_probe.dylib')],
                                       capture_output=True, text=True).stdout.split()
            for symbol in ('_socket', '_connect', '_sendto', '_recvfrom', '_getaddrinfo'):
                self.assertNotIn(symbol, undefined)       # No networking.


if __name__ == '__main__':
    unittest.main()
