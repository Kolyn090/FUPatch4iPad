// Inspect only ordinary shipped patch-engine bindings; no DOM bootstrap executes.
import assert from 'node:assert/strict'
import { readFile, writeFile } from 'node:fs/promises'
import { join } from 'node:path'
import { pathToFileURL } from 'node:url'
import { parseAst } from '../ui/node_modules/rollup/dist/es/parseAst.js'
export async function loadDistribution(root, temporaryDirectory) {
  const web = join(root, 'mhfu_patch/web')
  const html = await readFile(join(web, 'index.html'), 'utf8')
  const entries = [...html.matchAll(/src="\.\/([^"\s]+\.js)"/g)]
  assert.equal(entries.length, 1)
  const code = await readFile(join(web, entries[0][1]), 'utf8')
  const ast = parseAst(code)
  function* walk(node) {
    if (!node || typeof node !== 'object') return
    if (typeof node.type === 'string') yield node
    for (const value of Object.values(node)) {
      if (Array.isArray(value)) for (const child of value) yield* walk(child)
      else if (value && typeof value === 'object') yield* walk(value)
    }
  }
  const nodes = [...walk(ast)]
  const find = marker => {
    const found = ast.body.filter(n => n.type === 'FunctionDeclaration' && n.async &&
      code.slice(n.start, n.end).includes(marker))
    assert.equal(found.length, 1, marker)
    return found[0]
  }
  const patch = find('CFBundleExecutable is missing from Info.plist')
  const sha = find('crypto.subtle.digest')
  const calls = nodes.filter(n => n.type === 'CallExpression' && n.callee.type === 'Identifier' && n.callee.name === patch.id.name)
  assert.equal(calls.length, 1)
  const manifest = calls[0].arguments[2]
  assert.equal(manifest.type, 'Identifier')
  const options = calls[0].arguments[3]
  assert.equal(options.type, 'ObjectExpression')
  const additions = options.properties.filter(p => p.key?.name === 'additions' || p.key?.value === 'additions')
  assert.equal(additions.length, 1)
  assert.equal(additions[0].value.type, 'Identifier')
  const bootstrap = ast.body.filter(n => n.type === 'ExpressionStatement' &&
    ((code.slice(n.start, n.end).includes('modulepreload') && code.slice(n.start, n.end).includes('MutationObserver')) ||
      code.slice(n.start, n.end).includes('.createRoot(document.getElementById("root"))')))
  assert.equal(bootstrap.length, 2)
  let executable = code
  for (const n of bootstrap.sort((a,b) => b.start-a.start)) executable = executable.slice(0,n.start)+executable.slice(n.end)
  executable += `\nexport { ${patch.id.name} as patchIpa, ${sha.id.name} as sha256Hex, ${manifest.name} as MANIFEST, ${additions[0].value.name} as ADDITIONS };\n`
  const module = join(temporaryDirectory, 'ordinary-shipped-engine.mjs')
  await writeFile(module, executable)
  return { browser: await import(pathToFileURL(module).href), restore: () => {} }
}
