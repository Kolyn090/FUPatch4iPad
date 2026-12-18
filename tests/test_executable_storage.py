"""Executable storage format v1 and the iPad Air M2 inventory layout allocation.

Uses the original decrypted arm64 executable from MHFU_GOLDEN (skipped when absent).
"""
import copy
import hashlib
import os
import unittest

from tests.common import ORIG_BIN, have
from mhfu_patch import engine, manifest
from mhfu_patch import executable_storage as storage

INVENTORY = 'ipad.inventory-layout'
PAYLOAD_SHA = 'ad34f4b0e6153da8c04a0ecf42c18ddf6932013ff94479ddd04be6acd5d8bdab'
# Accepted ordinary iPad Air M2 executable (physically tested).
IPAD_RESULT = '43d6ec9c66cf6e3f644924d9c7126915f3e4cb2d77ab45a787420224973bb1c6'
IPAD_NATIVE = '5b772ca46dfa27b387cc7b62e0a73910ed8c2b43f6917f51d62af0e89cfdb1f8'
# Previous iPad results, still accepted as upgrade inputs.
LEGACY_IPAD_NATIVE = 'd1b7ac193effccff6611da208479be188c109909a3cb8acd7257f7a021b19b30'
LEGACY_IPAD_EXPANDED = 'ea3d5ecc59d63edd526eb8b0cada20e8ed35b2b3f0e29bcce738d42a2468bd3f'
BRK = bytes.fromhex('000020d4')


def ipad(m):
    return next(p for p in m['profiles'] if p['id'] == 'ipad-air-m2')


def inventory_steps(m):
    return [s for s in ipad(m)['steps'] if s['feature'] == 'ipad-inventory']


class LedgerTest(unittest.TestCase):
    def setUp(self):
        self.m = manifest.load_set()
        self.l = self.m['executable_storage']

    def test_allocation(self):
        (a,) = self.l['allocations']
        self.assertEqual((a['id'], a['feature'], a['offset'], a['size'], a['alignment'], a['dependencies']),
                         (INVENTORY, 'ipad-inventory', 0, 3996, 16, []))
        self.assertEqual(hashlib.sha256(bytes.fromhex(a['payload'])).hexdigest(), PAYLOAD_SHA)
        self.assertEqual(self.l['remaining_capacity'], storage.CAP - 3996)
        self.assertEqual(len(inventory_steps(self.m)), 12)

    def test_scope_only_ipad(self):
        results = {p['result_sha256']: p['id'] for p in self.m['profiles']}
        for pair in self.l['qualified']:
            expected = [INVENTORY] if results.get(pair['expanded_sha256']) == 'ipad-air-m2' else []
            self.assertEqual(pair['allocations'], expected)

    def test_invalid_scope_rejected(self):
        for bad in (['missing'], [INVENTORY, INVENTORY], 'x', [1]):
            ledger = copy.deepcopy(self.l)
            ledger['qualified'][0]['allocations'] = bad
            with self.subTest(bad=bad), self.assertRaises(storage.StorageError):
                storage.validate_ledger(ledger)
        ledger = copy.deepcopy(self.l)
        ledger['allocations'].append(dict(id='dep', feature='fixture', offset=4096, size=4, alignment=4,
                                          dependencies=[INVENTORY], payload='1f2003d5'))
        ledger['remaining_capacity'] -= 4
        ledger['qualified'][0]['allocations'] = ['dep']
        with self.assertRaises(storage.StorageError):
            storage.validate_ledger(ledger)

    def test_overlapping_allocation_rejected(self):
        ledger = copy.deepcopy(self.l)
        ledger['allocations'].append(dict(id='overlap', feature='fixture', offset=16, size=4, alignment=4,
                                          dependencies=[], payload='1f2003d5'))
        ledger['remaining_capacity'] -= 4
        with self.assertRaises(storage.StorageError):
            storage.validate_ledger(ledger)

    def test_unqualified_manifest_result_rejected(self):
        m = copy.deepcopy(self.m)
        ipad(m)['result_sha256'] = '0' * 64
        with self.assertRaises(manifest.ManifestError):
            manifest.validate(m)


@unittest.skipUnless(have(ORIG_BIN), 'golden binary not available')
class StorageBinaryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(ORIG_BIN, 'rb') as fh:
            cls.orig = fh.read()
        cls.m = manifest.load_set()
        cls.out = {p['id']: engine.apply_steps(cls.orig, cls.m, profile=p['id'])[0] for p in cls.m['profiles']}

    def test_results_segment_and_scope(self):
        for p in self.m['profiles']:
            out = self.out[p['id']]
            with self.subTest(profile=p['id']):
                self.assertEqual(storage.sha(out), p['result_sha256'])
                self.assertEqual(len(out), len(self.orig) + storage.CAP)
                self.assertEqual([s[0] for s in storage.segments(out)],
                                 ['__PAGEZERO', '__TEXT', '__DATA', '__FUPATCH', '__LINKEDIT'])
                segment = out[storage.FILE:storage.FILE + storage.CAP]
                if p['id'] == 'ipad-air-m2':
                    a = self.m['executable_storage']['allocations'][0]
                    self.assertEqual(segment[:a['size']], bytes.fromhex(a['payload']))
                    self.assertEqual(segment[a['size']:], BRK * ((storage.CAP - a['size']) // 4))
                else:
                    self.assertEqual(segment, BRK * (storage.CAP // 4))
        self.assertEqual(storage.sha(self.out['ipad-air-m2']), IPAD_RESULT)

    def test_inventory_hooks_are_the_only_native_change(self):
        native = storage.normalize(self.out['ipad-air-m2'], self.m['executable_storage'])
        self.assertEqual(storage.sha(native), IPAD_NATIVE)
        without = copy.deepcopy(self.m)
        ipad(without)['steps'] = [s for s in ipad(without)['steps'] if s['feature'] != 'ipad-inventory']
        ipad(without)['result_sha256'] = LEGACY_IPAD_EXPANDED
        ipad(without)['native_result_sha256'] = LEGACY_IPAD_NATIVE
        legacy = storage.normalize(engine.apply_steps(self.orig, without, profile='ipad-air-m2')[0],
                                   without['executable_storage'])
        self.assertEqual(storage.sha(legacy), LEGACY_IPAD_NATIVE)
        changed = bytearray(legacy)
        for step in inventory_steps(self.m):
            off = int(step['vaddr'], 16) - 0x100000000
            self.assertEqual(legacy[off:off + 4].hex(), step['expect'])
            changed[off:off + 4] = bytes.fromhex(step['replace'])
        self.assertEqual(bytes(changed), native)

    def test_hooks_reach_the_segment(self):
        for step in inventory_steps(self.m):
            word = int.from_bytes(bytes.fromhex(step['replace']), 'little')
            self.assertIn(word >> 26, (0b100101, 0b000101), step['id'])  # BL or B
            imm = word & 0x3ffffff
            imm = imm - (1 << 26) if imm >> 25 else imm
            target = int(step['vaddr'], 16) + imm * 4
            self.assertTrue(storage.VM <= target < storage.VM + 3996, step['id'])

    def test_idempotent_and_upgrades(self):
        target = self.out['ipad-air-m2']
        legacy_expanded = storage.expand(
            storage.normalize(target, self.m['executable_storage']), self.m['executable_storage'], IPAD_RESULT)
        self.assertEqual(legacy_expanded, target)
        for name, source in [('result', target),
                             ('native', storage.normalize(target, self.m['executable_storage']))]:
            with self.subTest(input=name):
                self.assertEqual(engine.apply_steps(source, self.m, profile='ipad-air-m2')[0], target)
        # Previous iPad output (without the inventory layout) upgrades to the new result.
        without = copy.deepcopy(self.m)
        ipad(without)['steps'] = [s for s in ipad(without)['steps'] if s['feature'] != 'ipad-inventory']
        ipad(without)['result_sha256'] = LEGACY_IPAD_EXPANDED
        ipad(without)['native_result_sha256'] = LEGACY_IPAD_NATIVE
        previous = engine.apply_steps(self.orig, without, profile='ipad-air-m2')[0]
        self.assertEqual(storage.sha(previous), LEGACY_IPAD_EXPANDED)
        self.assertEqual(manifest.classify(self.m, LEGACY_IPAD_EXPANDED), 'intermediate')
        self.assertEqual(engine.apply_steps(previous, self.m, profile='ipad-air-m2')[0], target)
        # Every iPhone result patches to itself.
        for p in self.m['profiles']:
            with self.subTest(profile=p['id']):
                self.assertEqual(engine.apply_steps(self.out[p['id']], self.m, profile=p['id'])[0], self.out[p['id']])

    def test_damaged_or_unknown_inputs_rejected(self):
        good = self.out['ipad-air-m2']
        hook = int(inventory_steps(self.m)[6]['vaddr'], 16) - 0x100000000
        for at in (hook, storage.FILE + 100, storage.FILE + storage.CAP - 1):
            bad = bytearray(good)
            bad[at] ^= 1
            bad = bytes(bad)
            m = copy.deepcopy(self.m)
            m['slice']['intermediate_sha256'].append(storage.sha(bad))
            with self.subTest(offset=hex(at)), self.assertRaises((engine.PatchError, engine.StepMismatch)):
                engine.apply_steps(bad, m, profile='ipad-air-m2')
            with self.subTest(offset=hex(at), manifest='unchanged'), self.assertRaises(engine.PatchError):
                engine.apply_steps(bad, self.m, profile='ipad-air-m2')
        with self.assertRaises(engine.PatchError):
            engine.apply_steps(self.orig[:-1] + b'\1', self.m, profile='ipad-air-m2')

    def test_iphone_results_ignore_inventory(self):
        for p in self.m['profiles']:
            if p['id'] != 'ipad-air-m2':
                self.assertFalse([s for s in p['steps'] if s['feature'] == 'ipad-inventory'])


if __name__ == '__main__':
    unittest.main()
