// Exercise Vite-bundled browser code with temporary, in-memory ZIP fixtures.
// No server, game, IPA delivery or private executable is emitted.
import assert from 'node:assert/strict'
import { readFile, writeFile, mkdtemp, rm } from 'node:fs/promises'
import { tmpdir } from 'node:os'
import { resolve, join } from 'node:path'
import { pathToFileURL } from 'node:url'
import { test, after } from 'node:test'
import { build } from '../ui/node_modules/vite/dist/node/index.js'
import { zipSync, unzipSync } from '../ui/node_modules/fflate/esm/index.mjs'
import { loadDistribution } from './load_browser_distribution.mjs'

const root = resolve(import.meta.dirname, '..')
const directory = await mkdtemp(join(tmpdir(), 'mhfu-browser-phase17-'))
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
  'export { serializePlist, parsePlist } from ' + JSON.stringify(join(root, 'ui/src/lib/plist.ts')),
].join('\n'))
await build({
  root: join(root, 'ui'), configFile: false, logLevel: 'error',
  build: {
    outDir: join(directory, 'bundle'), emptyOutDir: true,
    lib: { entry, formats: ['es'], fileName: () => 'browser.mjs' },
  },
})
  browser = await import(pathToFileURL(join(directory, 'bundle/browser.mjs')).href)
}
const original = new Uint8Array(await readFile(process.env.MHFU_BROWSER_ORIGINAL ??
  join(root, 'test-fixtures-private/original-executable.bin')))
const rootMember = 'Payload/MH Unite.app/'
const executable = rootMember + 'MH Unite'
// Fixed synthetic binary-plist fixture; the browser input parser requires bplist00.
const plist = new Uint8Array(Buffer.from('YnBsaXN0MDDUAQIDBAUGBwhfEBJDRkJ1bmRsZUV4ZWN1dGFibGVfEBJDRkJ1bmRsZUlkZW50aWZpZXJfEBpDRkJ1bmRsZVNob3J0VmVyc2lvblN0cmluZ15VSURldmljZUZhbWlseVhNSCBVbml0ZV8QFGxvY2FsLmZ1cGF0Y2guc2FtcGxlVzEuMDAuMTGhCRABCBEmO1hncIePkQAAAAAAAAEBAAAAAAAAAAoAAAAAAAAAAAAAAAAAAACT', 'base64'))
const unrelated = new Uint8Array([9, 8, 7, 6])
const input = zipSync({ [executable]: original,
  [rootMember + 'Info.plist']: plist, [rootMember + 'untouched.dat']: unrelated })

async function patch(bytes, manifest, profile, additions) {
  const parts = []
  const source = { size: bytes.length, read: async (a, n) => bytes.slice(a, a+n) }
  const result = await browser.patchIpa(source, part => { parts.push(part) },
    manifest, { profile, additions })
  const output = new Uint8Array(await new Blob(parts).arrayBuffer())
  return { result, members: unzipSync(output), output }
}

test('all ordinary profiles preserve pinned executable results and unrelated ranges', async () => {
  for (const profile of browser.MANIFEST.profiles) {
    const { result, members } = await patch(input, browser.MANIFEST, profile.id, browser.ADDITIONS)
    assert.equal(result.binarySha256, profile.result_sha256, profile.id)
    assert.deepEqual(members[rootMember + 'untouched.dat'], unrelated)
    const steps = [...browser.MANIFEST.binary_steps, ...profile.steps]
    const ranges = steps.map(s => [parseInt(s.vaddr, 16) - 0x100000000, s.expect.length/2])
    const actual = members[executable]
    assert.equal(actual.length, original.length)
    for (let i=0; i<original.length; i++) {
      if (original[i] !== actual[i])
        assert.ok(ranges.some(([a,n]) => i>=a && i<a+n), profile.id + ':' + i.toString(16))
    }
    if (profile.id === 'ipad-air-m2') {
      assert.equal(result.binarySha256, 'f4c5b289602fd96f73ea5b9faa52742b54c94e0cb7a3b5718582ee14070e066b')
      assert.ok(result.applied.includes('ipad.shell_bottle.cave'))
      assert.ok(result.applied.includes('ipad.focus_cursor.hook'))
      assert.ok(result.applied.includes('ipad.focus_cursor.cave'))
    } else {
      assert.ok(!result.applied.includes('ipad.shell_bottle.cave'))
      assert.ok(!result.applied.some(id => id.startsWith('ipad.focus_cursor.')))
    }
  }
})
