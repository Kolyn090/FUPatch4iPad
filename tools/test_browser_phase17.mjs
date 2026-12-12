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
  'export { MANIFEST, ADDITIONS, prepareMhnet } from ' + JSON.stringify(join(root, 'ui/src/lib/manifest.ts')),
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
  resolve(root, '../FUPatch4iPad-analysis/test-fixtures/mh_unite_original_arm64')))
const phase17 = new Uint8Array(await readFile(process.env.MHFU_BROWSER_ACCEPTED_EXE ??
  join(root, 'multiplayer/local/phase17/browser-integration/accepted-executable.bin')))
assert.equal(await browser.sha256Hex(phase17), '379ffad6fa49a97552bdfb1cda28da6404074ae23c44a63d065d4615dc5ba6e1')
const accepted = phase17.slice()
const focus = browser.MANIFEST.profiles.find(p => p.id === 'ipad-air-m2').steps
  .filter(s => s.id.startsWith('ipad.focus_cursor.'))
assert.equal(focus.length, 2)
for (const step of focus) {
  const offset = parseInt(step.vaddr, 16) - 0x100000000
  assert.deepEqual(accepted.slice(offset, offset + step.expect.length/2), new Uint8Array(Buffer.from(step.expect, 'hex')))
  accepted.set(Buffer.from(step.replace, 'hex'), offset)
}
assert.equal(await browser.sha256Hex(accepted), '642103eb172b5190a8478671032f905d20765c710be8483d41eb2a56c3b8db29')
const rootMember = 'Payload/MH Unite.app/'
const executable = rootMember + 'MH Unite'
const identity = 'local.fupatch.mhfu.mhnet'
// Fixed synthetic binary-plist fixture; the browser input parser requires bplist00.
const plist = new Uint8Array(Buffer.from('YnBsaXN0MDDUAQIDBAUGBwhfEBJDRkJ1bmRsZUV4ZWN1dGFibGVfEBJDRkJ1bmRsZUlkZW50aWZpZXJfEBpDRkJ1bmRsZVNob3J0VmVyc2lvblN0cmluZ15VSURldmljZUZhbWlseVhNSCBVbml0ZV8QGGxvY2FsLmZ1cGF0Y2gubWhmdS5taG5ldFcxLjAwLjExoQkQAQgRJjtYZ3CLk5UAAAAAAAABAQAAAAAAAAAKAAAAAAAAAAAAAAAAAAAAlw==', 'base64'))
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

test('optional MHNet iPad browser executable equals Phase17 plus only the guarded focus delta', async () => {
  const { manifest, additions } = await browser.prepareMhnet('ipad-air-m2')
  const { result, members } = await patch(input, manifest, 'ipad-air-m2', additions)
  assert.equal(result.binarySha256, '642103eb172b5190a8478671032f905d20765c710be8483d41eb2a56c3b8db29')
  assert.deepEqual(members[executable], accepted)
  assert.equal(await browser.sha256Hex(members[rootMember+'Frameworks/libmhnet_native.dylib']),
    '2932e9eed64970be6a43d4c2bac355cee4b86361826ef4c2b864b86265a59037')
  // Output uses the existing XML serializer; check identity without feeding it
  // back to the binary-only input parser.
  assert.ok(new TextDecoder().decode(members[rootMember+'Info.plist']).includes(identity))
  assert.deepEqual(members[rootMember+'untouched.dat'], unrelated)
})

test('optional MHNet iPhone profile retains its existing result', async () => {
  const { manifest, additions } = await browser.prepareMhnet('iphone12-14')
  const { result } = await patch(input, manifest, 'iphone12-14', additions)
  assert.equal(result.binarySha256, '1b1de4f3de1c040110277c1e1eee21ed3111160171380bacbcd4b55488a7f044')
})

test('ordinary iPad executable with supported binary plist upgrades to accepted MHNet bytes', async () => {
  const ordinary = await patch(input, browser.MANIFEST, 'ipad-air-m2', browser.ADDITIONS)
  const { manifest, additions } = await browser.prepareMhnet('ipad-air-m2')
  const supportedInput = zipSync({ ...ordinary.members, [rootMember+'Info.plist']: plist })
  const upgraded = await patch(supportedInput, manifest, 'ipad-air-m2', additions)
  assert.deepEqual(upgraded.members[executable], accepted)
})

test('preserved Phase17 MHNet input upgrades without unrelated executable changes', async () => {
  const { manifest, additions } = await browser.prepareMhnet('ipad-air-m2')
  const before = zipSync({ [executable]: phase17, [rootMember+'Info.plist']: plist })
  const upgraded = await patch(before, manifest, 'ipad-air-m2', additions)
  assert.deepEqual(upgraded.members[executable], accepted)
})

test('MHNet asset integrity guard rejects corrupted fetch data', async () => {
  const fetchBefore = globalThis.fetch
  globalThis.fetch = async () => new Response(new Uint8Array([1,2,3]))
  try { await assert.rejects(browser.prepareMhnet('ipad-air-m2'), /asset hash mismatch/) }
  finally { globalThis.fetch = fetchBefore }
})
