/// <reference path="../ui/node_modules/@types/node/index.d.ts" />
import assert from 'node:assert/strict'
import { test } from 'node:test'
import { parsePlist, serializePlist } from '../ui/src/lib/plist'
test('XML output can be read again for binary package updates', () => {
  const original = { name: '<&>"\'', array: [1, -2, 3.5, true, false, '', {}, []], date: new Date('2026-12-12T00:00:00Z'), data: new Uint8Array([0,255,128]) }
  const actual = parsePlist(serializePlist(original)) as typeof original
  assert.equal(actual.name, original.name)
  assert.deepEqual(JSON.parse(JSON.stringify(actual.array)), original.array)
  assert.deepEqual(actual.data,original.data)
  assert.deepEqual(actual.date,original.date)
})
test('XML rejects external entities, duplicate keys, trailing and deep content', () => {
  for (const xml of [
    '<!DOCTYPE plist [<!ENTITY x SYSTEM "file:///secret">]><plist version="1.0"><string>&x;</string></plist>',
    '<plist version="1.0"><dict><key>a</key><true/><key>a</key><false/></dict></plist>',
    '<plist version="1.0"><string>x</string><string>y</string></plist>',
    '<plist version="1.0">'+'<array>'.repeat(70)+'<true/>'+'</array>'.repeat(70)+'</plist>',
  ]) assert.throws(() => parsePlist(new TextEncoder().encode(xml)))
})
