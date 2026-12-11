# I8 native MHNet settings

Source implementation; manual acceptance pending. No tests/gameplay or IPA build performed.
ARM64 syntax-only compilation with Wall/Wextra/Werror passed. The final standalone ARM64 dylib
linked successfully with UIKit at multiplayer/local/i8/native-settings/libmhnet_native.dylib;
this does not establish physical UIKit behavior. The working r3 transport and ownership implementation is retained.

## Open and use

Outside a session, hold three fingers on the game window for 1.2 seconds. This presents an
independent UIKit form sheet; it does not invoke any original game UI routine or send gameplay
input. Leave the hall and wait for retirement first; the readiness bridge rejects opening while
an adapter generation remains outstanding. The recognizer permits simultaneous gestures and
does not cancel/delay game touches. Physical interaction/accessibility remains unverified.

Select existing LAN, an official internet server, or add a named custom LAN/private-IPv4 or
TCP-relay hostname profile. Custom profiles can be deleted after selecting another profile.
Transport/ports/offset come from existing profile defaults and PPSSPP metadata (PRO27312,
relay27313, internet offset10000; LAN offset0). Existing custom files retain nondefault values;
the basic add dialog does not expose advanced port editing. Unsupported direct internet entries
are shown unavailable and cannot be saved. LAN requires the existing LAN server or a custom
LAN profile; it never invents a LAN endpoint.

Choose Hall01–24, matching PPSSPP. Changes save immediately; Done dismisses. Errors are shown
without claiming success. The profile store uses save_profile_store; mhnet.json retains its
other fields and is atomically rewritten only after existing configuration/profile validation.
Two-file saves roll back the profile file on an ordinary mhnet write failure. A process crash
between file replacements is not a transactional two-file commit: inspect settings if interrupted.
No saves, MAC, diagnostic settings or active transport objects are modified.

## Actual native hall ID

The successful r3 log has config hall24000 / PRO index5. It also records native setPlayerGroup
requests24005 on the first three attempts, then24000 on successful generation4. Thus the original
game can request different native custom IDs; configuration alone did not force its requested ID.
The operator separately reports successful24005/MHP2Q005 and Wi-Fi plus cellular gameplay.
These observations do not establish a constant native ID or prove the unexercised host roles.

The UI selects only the validated PRO Q-group. At each setPlayerGroup hook, MHNet records the
actual valid custom ID. At the next start, panel-enabled settings reload from the existing files;
only profile/LAN/hall fields are copied into the adapter, and only with no active/pending or
unretired generation. The effective native hall key is the observed request; selected PRO index
stays independent. Rank/invalid native IDs remain refused. settings.next_session logs actual
native_hall, pro_index and applied, never host/MAC. Legacy file-only behavior is unchanged until
the panel successfully saves once. This opt-in is persisted in NSUserDefaults; removing the
config files does not silently manufacture a valid selection. Failed reloads retain the existing
configuration; inspect the next-session applied record if changes do not take effect.

## Official list

Refresh explicitly from the panel, outside a session. HTTPS metadata first:
https://metadata.ppsspp.org/adhoc-servers.json
then https://raw.githubusercontent.com/hrydgard/ppsspp/master/assets/adhoc-servers.json.
Downloads use NSURLSession without ATS exceptions. HTTP200 and final HTTPS plus the existing
PPSSPP-list parser validate the response before atomic cache replacement. The temporary file is
size-checked before reading/parsing. Failed downloads leave the validated cache intact. Cached
list is preferred offline; the bundled snapshot is fallback. No automatic profile switch or server
connection is made. Refresh is asynchronous; game hooks do not fetch lists. Download temporary
files are NSURLSession-owned, not retained diagnostic evidence.

Future packaging must include resources/mhnet-official-servers.json at the app-bundle root;
build_ios.sh copies that resource alongside the dylib and links UIKit/settings_panel.mm.
Existing r3 IPA is untouched. Panel usability, persistence, LAN/internet reselection, all24 halls
and Wi-Fi/cellular transitions need user-operated acceptance after separately authorized packaging.

## I8 r2 manual acceptance

Operator reports manual I8 r2 PASS for UIKit settings panel, hall selection and seat interaction. This is observed acceptance for the exercised session; all24 halls, every profile operation, occupied-seat contention and all platform/host-role combinations are not individually established. No new diagnostic log was reviewed for this acceptance. No tests or rebuild were performed during checkpoint preparation.
