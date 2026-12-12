// Execute the shipped, minified patch engine itself in offline Node tests.
// Remove only DOM bootstrapping, then expose its existing bindings. No engine
// function is rebuilt, replaced or copied from TypeScript source.
import assert from 'node:assert/strict'
import { readFile, writeFile } from 'node:fs/promises'
import { basename, join } from 'node:path'
import { pathToFileURL } from 'node:url'
import { parseAst } from '../ui/node_modules/rollup/dist/es/parseAst.js'

export async function loadDistribution(root, temporaryDirectory) {
  const web = join(root, 'mhfu_patch/web')
  const html = await readFile(join(web, 'index.html'), 'utf8')
  const matches = [...html.matchAll(/src="\.\/([^"\s]+\.js)"/g)]
  assert.equal(matches.length, 1, 'one shipped entry module')
  const code = await readFile(join(web, matches[0][1]), 'utf8')
  const ast = parseAst(code)
  const functions = ast.body.filter(n => n.type === 'FunctionDeclaration' && n.async)
  const find = marker => {
    const found = functions.filter(n => code.slice(n.start, n.end).includes(marker))
    assert.equal(found.length, 1, marker)
    return found[0]
  }
  const patch = find('CFBundleExecutable is missing from Info.plist')
  const prepare = find('MHNet is unavailable for this device profile')
  const sha = find('crypto.subtle.digest')
  const walk = function* (node) {
    if (!node || typeof node !== 'object') return
    if (typeof node.type === 'string') yield node
    for (const value of Object.values(node)) {
      if (Array.isArray(value)) for (const child of value) yield* walk(child)
      else if (value && typeof value === 'object') yield* walk(value)
    }
  }
  const body = [...walk(prepare.body)]
  const clones = body.filter(n => n.type === 'CallExpression' && n.callee.name === 'structuredClone')
  assert.equal(clones.length, 1)
  const manifest = clones[0].arguments[0]
  assert.equal(manifest.type, 'Identifier')
  const spreads = body.filter(n => n.type === 'SpreadElement' && n.argument.type === 'Identifier')
  assert.equal(spreads.length, 1)
  const bootstrap = ast.body.filter(n => n.type === 'ExpressionStatement' &&
    ((code.slice(n.start, n.end).includes('modulepreload') && code.slice(n.start, n.end).includes('MutationObserver')) ||
     code.slice(n.start, n.end).includes('.createRoot(document.getElementById("root"))')))
  assert.equal(bootstrap.length, 2, 'only preload and React mounting are omitted')
  let executable = code
  for (const node of bootstrap.toSorted((a, b) => b.start - a.start))
    executable = executable.slice(0, node.start) + executable.slice(node.end)
  executable += `\nexport { ${patch.id.name} as patchIpa, ${prepare.id.name} as prepareMhnet, ` +
    `${sha.id.name} as sha256Hex, ${manifest.name} as MANIFEST, ${spreads[0].argument.name} as ADDITIONS };\n`
  const module = join(temporaryDirectory, 'shipped-engine.mjs')
  await writeFile(module, executable)
  const originalFetch = globalThis.fetch
  globalThis.fetch = async (url, options) => {
    const text = String(url)
    if (text.startsWith('data:')) return originalFetch(url, options)
    const name = basename(new URL(text, 'https://offline.invalid/').pathname)
    assert.ok(!name.includes('..'))
    return new Response(await readFile(join(web, 'assets', name)))
  }
  try {
    return { browser: await import(pathToFileURL(module).href), restore: () => { globalThis.fetch = originalFetch } }
  } catch (error) {
    globalThis.fetch = originalFetch
    throw error
  }
}
