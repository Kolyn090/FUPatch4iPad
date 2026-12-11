import manifestJson from '../../../patches/mhfu-ios.json'
import storyboard from '../../../assets/LaunchScreen.storyboard?raw'

import type { PatchManifest } from './engine'

export const MANIFEST = manifestJson as unknown as PatchManifest

/** Member contents referenced by ``members_add[].source``. */
export const ADDITIONS: Record<string, Uint8Array> = {
  'assets/LaunchScreen.storyboard': new TextEncoder().encode(storyboard),
}

// Optional MHNet assets are fetched only after explicit selection; no game image is shipped.
import mhnetOverlay from '../../../patches/mhnet/overlay.json'
import runtimeUrl from '../../../patches/mhnet/libmhnet_native.dylib?url'
import configUrl from '../../../patches/mhnet/mhnet.json?url'
import profilesUrl from '../../../patches/mhnet/servers.json?url'
import listUrl from '../../../patches/mhnet/mhnet-official-servers.json?url'
import baseManifestText from '../../../patches/mhfu-ios.json?raw'
import { sha256Hex, PatchError } from './engine'

export const MHNET_PROFILES = ['ipad-air-m2', 'iphone12-14']
export async function prepareMhnet(profileId: string): Promise<{
  manifest: PatchManifest; additions: Record<string, Uint8Array>
}> {
  if (!MHNET_PROFILES.includes(profileId)) throw new PatchError('MHNet is unavailable for this device profile')
  if (await sha256Hex(new TextEncoder().encode(baseManifestText)) !== mhnetOverlay.base_manifest_sha256)
    throw new PatchError('MHNet assets do not match the device patch manifest')
  const additions = { ...ADDITIONS }
  const assets = [
    ['libmhnet_native.dylib', runtimeUrl, 'Frameworks/libmhnet_native.dylib'],
    ['mhnet.json', configUrl, 'MHNetConfig/mhnet.json'],
    ['servers.json', profilesUrl, 'MHNetConfig/servers.json'],
    ['mhnet-official-servers.json', listUrl, 'mhnet-official-servers.json'],
  ] as const
  const manifest: PatchManifest = structuredClone(MANIFEST)
  manifest.id += '-mhnet'
  manifest.slice.intermediate_sha256.push(...mhnetOverlay.known_mhnet_input_sha256)
  // Also accepts known ordinary device outputs, so MHNet can be added to a patched IPA.
  manifest.slice.intermediate_sha256.push(...(MANIFEST.profiles ?? []).map(p => p.result_sha256))
  for (const profile of manifest.profiles ?? []) {
    const overlay = mhnetOverlay.profiles[profile.id as keyof typeof mhnetOverlay.profiles]
    if (!overlay) continue
    if (overlay.base_sha256 !== profile.result_sha256) throw new PatchError('MHNet profile base mismatch')
    profile.label += " + MHNet"
    profile.steps.push(...overlay.steps)
    profile.result_sha256 = overlay.result_sha256
  }
  for (const [name, url, target] of assets) {
    const response = await fetch(url)
    if (!response.ok) throw new PatchError('Could not load MHNet asset: ' + name)
    const bytes = new Uint8Array(await response.arrayBuffer())
    if (await sha256Hex(bytes) !== mhnetOverlay.assets[name]) throw new PatchError('MHNet asset hash mismatch: ' + name)
    const source = 'mhnet/' + name
    additions[source] = bytes
    manifest.members_add.push({ name: 'Payload/MH Unite.app/' + target, source, replace_existing: true })
  }
  manifest.info_changes.set = { ...manifest.info_changes.set,
    NSLocalNetworkUsageDescription: 'MHNet connects to other hunters and multiplayer servers.' }
  return { manifest, additions }
}
