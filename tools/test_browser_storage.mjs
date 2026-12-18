// Executable storage and iPad inventory layout in the browser engine, with Python parity.
// Uses temporary in-memory ZIP fixtures around the original executable; no IPA is written.
//   MHFU_BROWSER_ORIGINAL=<original arm64 executable> node --test tools/test_browser_storage.mjs
//   MHFU_BROWSER_DISTRIBUTION=1 ... checks the shipped mhfu_patch/web bundle instead.
import assert from 'node:assert/strict'
import { execFileSync } from 'node:child_process'
import { readFile, writeFile, mkdtemp, rm } from 'node:fs/promises'
import { tmpdir } from 'node:os'
import { resolve, join } from 'node:path'
import { pathToFileURL } from 'node:url'
import { test, after } from 'node:test'
import { build } from '../ui/node_modules/vite/dist/node/index.js'
import { zipSync, unzipSync } from '../ui/node_modules/fflate/esm/index.mjs'
import { loadDistribution } from './load_browser_distribution.mjs'

const root = resolve(import.meta.dirname, '..')
const directory = await mkdtemp(join(tmpdir(), 'mhfu-browser-storage-'))
after(() => rm(directory, { recursive: true, force: true }))
let browser
if (process.env.MHFU_BROWSER_DISTRIBUTION === '1') {
  const shipped = await loadDistribution(root, directory)
  browser = shipped.browser
  after(shipped.restore)
} else {
  const entry = join(directory, 'entry.ts')
  await writeFile(entry, [
    'export { MANIFEST, ADDITIONS } from ' + JSON.stringify(join(root, 'ui/src/lib/manifest.ts')),
    'export { patchIpa, sha256Hex } from ' + JSON.stringify(join(root, 'ui/src/lib/engine.ts')),
  ].join('\n'))
  await build({
    root: join(root, 'ui'), configFile: false, logLevel: 'error',
    build: { outDir: join(directory, 'bundle'), emptyOutDir: true,
      lib: { entry, formats: ['es'], fileName: () => 'browser.mjs' } },
  })
  browser = await import(pathToFileURL(join(directory, 'bundle/browser.mjs')).href)
}

const originalPath = process.env.MHFU_BROWSER_ORIGINAL ?? join(root, 'test-fixtures-private/original-executable.bin')
const original = new Uint8Array(await readFile(originalPath))
const rootMember = 'Payload/MH Unite.app/'
const executable = rootMember + 'MH Unite'
const plist = new Uint8Array(Buffer.from('YnBsaXN0MDDUAQIDBAUGBwhfEBJDRkJ1bmRsZUV4ZWN1dGFibGVfEBJDRkJ1bmRsZUlkZW50aWZpZXJfEBpDRkJ1bmRsZVNob3J0VmVyc2lvblN0cmluZ15VSURldmljZUZhbWlseVhNSCBVbml0ZV8QFGxvY2FsLmZ1cGF0Y2guc2FtcGxlVzEuMDAuMTGhCRABCBEmO1hncIePkQAAAAAAAAEBAAAAAAAAAAoAAAAAAAAAAAAAAAAAAACT', 'base64'))
const wrap = exe => zipSync({ [executable]: exe, [rootMember + 'Info.plist']: plist })
const IPAD_RESULT = '43d6ec9c66cf6e3f644924d9c7126915f3e4cb2d77ab45a787420224973bb1c6'
const FILE = 0x738000, CAP = 0x10000

async function patch(bytes, manifest, profile) {
  const parts = []
  const source = { size: bytes.length, read: async (a, n) => bytes.slice(a, a + n) }
  const result = await browser.patchIpa(source, part => { parts.push(part) },
    manifest, { profile, additions: browser.ADDITIONS })
  return { result, exe: unzipSync(new Uint8Array(await new Blob(parts).arrayBuffer()))[executable] }
}

// Python engine output for every profile, written to a temporary folder.
const python = join(directory, 'python')
execFileSync('python3', ['-c', `
import os, sys
sys.path.insert(0, sys.argv[1])
from mhfu_patch import engine, manifest
m = manifest.load_set(); raw = open(sys.argv[2], 'rb').read(); os.makedirs(sys.argv[3])
for p in m['profiles']:
    open(os.path.join(sys.argv[3], p['id']), 'wb').write(engine.apply_steps(raw, m, profile=p['id'])[0])
# Previous published iPad Air M2 result (before the inventory layout), an upgrade input.
ipad = next(p for p in m['profiles'] if p['id'] == 'ipad-air-m2')
ipad['steps'] = [s for s in ipad['steps'] if s['feature'] != 'ipad-inventory']
ipad['result_sha256'] = 'ea3d5ecc59d63edd526eb8b0cada20e8ed35b2b3f0e29bcce738d42a2468bd3f'
ipad['native_result_sha256'] = 'd1b7ac193effccff6611da208479be188c109909a3cb8acd7257f7a021b19b30'
open(os.path.join(sys.argv[3], 'ipad-previous'), 'wb').write(engine.apply_steps(raw, m, profile='ipad-air-m2')[0])
`, root, originalPath, python])

const outputs = {}
test('every profile matches the Python engine byte for byte', async () => {
  for (const profile of browser.MANIFEST.profiles) {
    const { result, exe } = await patch(wrap(original), browser.MANIFEST, profile.id)
    assert.equal(result.binarySha256, profile.result_sha256, profile.id)
    assert.deepEqual(exe, new Uint8Array(await readFile(join(python, profile.id))), profile.id)
    assert.equal(exe.length, original.length + CAP)
    const segment = exe.slice(FILE, FILE + CAP)
    const inventory = result.applied.filter(id => id.startsWith('ipad.inventory.'))
    if (profile.id === 'ipad-air-m2') {
      assert.equal(result.binarySha256, IPAD_RESULT)
      assert.equal(inventory.length, 12)
      const [a] = browser.MANIFEST.executable_storage.allocations
      assert.deepEqual(segment.slice(0, a.size), new Uint8Array(Buffer.from(a.payload, 'hex')))
    } else {
      assert.equal(inventory.length, 0)
      for (let i = 0; i < CAP; i += 4) assert.deepEqual([...segment.slice(i, i + 4)], [0, 0, 0x20, 0xd4], profile.id)
    }
    outputs[profile.id] = exe
  }
})

test('repeat patching and upgrades are stable', async () => {
  for (const profile of browser.MANIFEST.profiles) {
    const { result, exe } = await patch(wrap(outputs[profile.id]), browser.MANIFEST, profile.id)
    assert.deepEqual(exe, outputs[profile.id], profile.id)
    assert.equal(result.binarySha256, profile.result_sha256)
  }
  const previous = new Uint8Array(await readFile(join(python, 'ipad-previous')))
  assert.equal(await browser.sha256Hex(previous), 'ea3d5ecc59d63edd526eb8b0cada20e8ed35b2b3f0e29bcce738d42a2468bd3f')
  const { exe } = await patch(wrap(previous), browser.MANIFEST, 'ipad-air-m2')
  assert.deepEqual(exe, outputs['ipad-air-m2'])
})

test('damaged inputs and invalid allocation scopes are rejected', async () => {
  const good = outputs['ipad-air-m2']
  for (const at of [FILE + 100, FILE + CAP - 1, 0x3fb004]) {
    const bad = good.slice(); bad[at] ^= 1
    await assert.rejects(patch(wrap(bad), browser.MANIFEST, 'ipad-air-m2'))
  }
  for (const scope of [['missing'], ['ipad.inventory-layout', 'ipad.inventory-layout']]) {
    const m = structuredClone(browser.MANIFEST)
    m.executable_storage.qualified.at(-1).allocations = scope
    await assert.rejects(patch(wrap(original), m, 'ipad-air-m2'), /allocation scope/)
  }
})
