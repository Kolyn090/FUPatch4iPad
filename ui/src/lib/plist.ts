export class PlistError extends Error {}

function startsWith(bytes: Uint8Array, text: string): boolean {
  if (bytes.length < text.length) return false
  for (let i = 0; i < text.length; i++) {
    if (bytes[i] !== text.charCodeAt(i)) return false
  }
  return true
}

function readUInt(bytes: Uint8Array, offset: number, size: number): number {
  let value = 0
  for (let i = 0; i < size; i++) value = value * 256 + bytes[offset + i]
  return value
}

/** Parse an Apple binary property list (bplist00). */
export function parseBinaryPlist(bytes: Uint8Array): unknown {
  if (bytes.length < 40 || !startsWith(bytes, 'bplist00')) {
    throw new PlistError('not a binary property list')
  }
  const trailer = bytes.length - 32
  const offsetSize = bytes[trailer + 6]
  const refSize = bytes[trailer + 7]
  const numObjects = readUInt(bytes, trailer + 8, 8)
  const topObject = readUInt(bytes, trailer + 16, 8)
  const offsetTable = readUInt(bytes, trailer + 24, 8)
  if (!offsetSize || !refSize || numObjects < 1) {
    throw new PlistError('corrupt binary property list trailer')
  }
  const offsets: number[] = []
  for (let i = 0; i < numObjects; i++) {
    offsets.push(readUInt(bytes, offsetTable + i * offsetSize, offsetSize))
  }
  const cache = new Map<number, unknown>()

  const lengthAt = (offset: number): [number, number] => {
    const low = bytes[offset] & 0x0f
    if (low !== 0x0f) return [low, offset + 1]
    const marker = bytes[offset + 1]
    if (marker >> 4 !== 0x1) throw new PlistError('bad length object')
    const size = 1 << (marker & 0x0f)
    return [readUInt(bytes, offset + 2, size), offset + 2 + size]
  }

  const object = (ref: number): unknown => {
    if (ref < 0 || ref >= numObjects) throw new PlistError('bad object reference')
    if (cache.has(ref)) return cache.get(ref)
    const offset = offsets[ref]
    const marker = bytes[offset]
    const kind = marker >> 4
    const low = marker & 0x0f
    let value: unknown
    if (kind === 0x0) {
      if (low === 0x8) value = false
      else if (low === 0x9) value = true
      else if (low === 0x0) value = null
      else throw new PlistError('unknown simple object')
    } else if (kind === 0x1) {
      const size = 1 << low
      let number = 0
      for (let i = 0; i < size; i++) number = number * 256 + bytes[offset + 1 + i]
      value = number
    } else if (kind === 0x2) {
      const size = 1 << low
      const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)
      value = size === 4 ? view.getFloat32(offset + 1, false) : view.getFloat64(offset + 1, false)
    } else if (kind === 0x3) {
      const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)
      const seconds = view.getFloat64(offset + 1, false)
      value = new Date(Date.UTC(2001, 0, 1) + seconds * 1000)
    } else if (kind === 0x4) {
      const [size, start] = lengthAt(offset)
      value = bytes.slice(start, start + size)
    } else if (kind === 0x5) {
      const [size, start] = lengthAt(offset)
      let text = ''
      for (let i = 0; i < size; i++) text += String.fromCharCode(bytes[start + i])
      value = text
    } else if (kind === 0x6) {
      const [size, start] = lengthAt(offset)
      let text = ''
      for (let i = 0; i < size; i++) {
        text += String.fromCharCode(
          (bytes[start + i * 2] << 8) | bytes[start + i * 2 + 1],
        )
      }
      value = text
    } else if (kind === 0x8) {
      value = { UID: readUInt(bytes, offset + 1, low + 1) }
    } else if (kind === 0x0a || kind === 0x0c) {
      const [size, start] = lengthAt(offset)
      const items: unknown[] = []
      for (let i = 0; i < size; i++) {
        items.push(object(readUInt(bytes, start + i * refSize, refSize)))
      }
      value = items
    } else if (kind === 0x0d) {
      const [size, start] = lengthAt(offset)
      const dict: Record<string, unknown> = Object.create(null)
      for (let i = 0; i < size; i++) {
        const key = object(readUInt(bytes, start + i * refSize, refSize))
        const item = object(
          readUInt(bytes, start + (size + i) * refSize, refSize),
        )
        if (typeof key !== 'string') throw new PlistError('non-string dictionary key')
        dict[key] = item
      }
      value = dict
    } else {
      throw new PlistError('unsupported binary plist object type')
    }
    cache.set(ref, value)
    return value
  }

  return object(topObject)
}

function escapeXml(text: string): string {
  return text
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&apos;')
}

const BASE64 =
  'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'

function base64(data: Uint8Array): string {
  let out = ''
  for (let i = 0; i < data.length; i += 3) {
    const a = data[i]
    const b = i + 1 < data.length ? data[i + 1] : 0
    const c = i + 2 < data.length ? data[i + 2] : 0
    out += BASE64[a >> 2]
    out += BASE64[((a & 3) << 4) | (b >> 4)]
    out += i + 1 < data.length ? BASE64[((b & 15) << 2) | (c >> 6)] : '='
    out += i + 2 < data.length ? BASE64[c & 63] : '='
  }
  return out
}

function xmlValue(value: unknown, indent: string): string {
  const inner = indent + '\t'
  if (value === null || value === undefined) return '<string></string>'
  if (typeof value === 'boolean') return value ? '<true/>' : '<false/>'
  if (typeof value === 'number') {
    return Number.isInteger(value)
      ? `<integer>${value}</integer>`
      : `<real>${value}</real>`
  }
  if (typeof value === 'string') {
    return `<string>${escapeXml(value)}</string>`
  }
  if (value instanceof Date) {
    return `<date>${value.toISOString().replace(/\.\d{3}Z$/, 'Z')}</date>`
  }
  if (value instanceof Uint8Array) {
    return `<data>${base64(value)}</data>`
  }
  if (Array.isArray(value)) {
    if (value.length === 0) return '<array/>'
    const body = value.map((item) => inner + xmlValue(item, inner)).join('\n')
    return `<array>\n${body}\n${indent}</array>`
  }
  if (typeof value === 'object') {
    const record = value as Record<string, unknown>
    const keys = Object.keys(record).sort()
    if (keys.length === 0) return '<dict/>'
    const body = keys
      .map(
        (key) =>
          `${inner}<key>${escapeXml(key)}</key>\n${inner}${xmlValue(record[key], inner)}`,
      )
      .join('\n')
    return `<dict>\n${body}\n${indent}</dict>`
  }
  throw new PlistError('cannot serialize plist value')
}

/** Serialize a property list as XML. iOS accepts XML and binary Info.plist. */
export function serializePlist(value: unknown): Uint8Array {
  const text =
    '<?xml version="1.0" encoding="UTF-8"?>\n' +
    '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" ' +
    '"http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n' +
    '<plist version="1.0">\n' +
    xmlValue(value, '') +
    '\n</plist>\n'
  return new TextEncoder().encode(text)
}

/** Read the XML form emitted by this patcher, without a DOM or external entities. */
export function parseXmlPlist(bytes: Uint8Array): unknown {
  if (bytes.length > 4 * 1024 * 1024) throw new PlistError('XML plist too large')
  let text = new TextDecoder('utf-8', { fatal: true }).decode(bytes).trim()
  text = text.replace(/^<\?xml[^?]*\?>\s*/, '')
  text = text.replace(/^<!DOCTYPE plist PUBLIC "-\/\/Apple\/\/DTD PLIST 1.0\/\/EN"\s+"http:\/\/www.apple.com\/DTDs\/PropertyList-1.0.dtd">\s*/, '')
  if (!text.startsWith('<plist version="1.0">') || !text.endsWith('</plist>')) throw new PlistError('invalid XML plist wrapper')
  text = text.slice(21, -8)
  let at = 0, objects = 0
  const skip = () => { while (/\s/.test(text[at] ?? '') && at < text.length) at++ }
  const take = (token: string) => {
    skip()
    if (!text.startsWith(token, at)) throw new PlistError('invalid XML plist syntax')
    at += token.length
  }
  const unescape = (value: string) => {
    if (value.includes('<') || /&(?!amp;|lt;|gt;|quot;|apos;|#\d+;|#x[0-9a-fA-F]+;)/.test(value)) throw new PlistError('invalid XML text/entity')
    return value.replace(/&(amp|lt|gt|quot|apos|#\d+|#x[0-9a-fA-F]+);/g, (_, entity: string) => {
      const named: Record<string,string> = {amp:'&',lt:'<',gt:'>',quot:'"',apos:"'"}
      if (named[entity]) return named[entity]
      const n = entity.startsWith('#x') ? parseInt(entity.slice(2),16) : Number(entity.slice(1))
      if (n <= 0 || n > 0x10ffff || (n >= 0xd800 && n <= 0xdfff)) throw new PlistError('invalid character entity')
      return String.fromCodePoint(n)
    })
  }
  const value = (depth: number): unknown => {
    if (depth > 64 || ++objects > 100000) throw new PlistError('XML plist nesting/object limit')
    skip()
    const token = /^<(dict|array|string|key|integer|real|date|data|true|false)(\/?)>/.exec(text.slice(at))
    if (!token) throw new PlistError('unsupported XML plist element')
    const tag = token[1], empty = token[2] === '/'
    at += token[0].length
    if (tag === 'true' || tag === 'false') {
      if (!empty) take('</' + tag + '>')
      return tag === 'true'
    }
    if (tag === 'dict' || tag === 'array') {
      const entries: unknown[] = [], record: Record<string,unknown> = Object.create(null)
      if (empty) return tag === 'dict' ? record : entries
      while (true) {
        skip()
        if (text.startsWith('</' + tag + '>', at)) break
        if (tag === 'array') entries.push(value(depth+1))
        else {
          if (!text.startsWith('<key>',at) && !text.startsWith('<key/>',at)) throw new PlistError('XML dictionary key required')
          const key = value(depth+1) as string
          if (Object.hasOwn(record,key)) throw new PlistError('duplicate XML dictionary key')
          record[key] = value(depth+1)
        }
      }
      take('</' + tag + '>')
      return tag === 'dict' ? record : entries
    }
    let raw = ''
    if (!empty) {
      const end = text.indexOf('</' + tag + '>', at)
      if (end < 0) throw new PlistError('unterminated XML plist element')
      raw = text.slice(at,end); at = end + tag.length + 3
    }
    if (tag === 'key' || tag === 'string') return unescape(raw)
    if (tag === 'integer' || tag === 'real') {
      if (!(tag === 'integer' ? /^[+-]?\d+$/ : /^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/).test(raw.trim())) throw new PlistError('invalid XML number')
      const n = Number(raw)
      if (!Number.isFinite(n)) throw new PlistError('nonfinite XML number')
      return n
    }
    if (tag === 'date') {
      const date = new Date(raw)
      if (!Number.isFinite(date.getTime())) throw new PlistError('invalid XML date')
      return date
    }
    const b64 = raw.replace(/\s/g,'')
    if (!/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(b64)) throw new PlistError('invalid XML data')
    return Uint8Array.from(atob(b64), c => c.charCodeAt(0))
  }
  const result = value(0); skip()
  if (at !== text.length) throw new PlistError('trailing XML content')
  return result
}

export function parsePlist(bytes: Uint8Array): unknown {
  if (startsWith(bytes, 'bplist00')) return parseBinaryPlist(bytes)
  if (startsWith(bytes, '<?xml') || startsWith(bytes, '<plist')) {
    return parseXmlPlist(bytes)
  }
  throw new PlistError('unknown Info.plist format')
}
