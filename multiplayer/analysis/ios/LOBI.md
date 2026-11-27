# Stage 3A Lobi responsibilities and crash verification

**CONFIRMED.** `LobiViewController` is a separate social/account/group/chat UI path. The inspected send/receive game paths go through `GameCenterSupport` and `GKMatch`. No edge forwarding game payloads through Lobi was recovered in that scoped trace. This does not rule out a coordination dependency elsewhere.

## Recovered methods

| IMP VA | Metadata name | Observed operation |
|---|---|---|
| `0x1003DE678` | `+getInstance` | Singleton access |
| `0x1003DE784` / `0x1003DE794` | `setStatus:` / `getStatus` | Int field at self +344 |
| `0x1003DE90C` | `signup:` | `isReady`, then `signupWithBaseName:handler:` |
| `0x1003DE974` | `isLogin` | Forwards `isReady`; does not inspect Game Center authentication |
| `0x1003DE98C` | `createGroup:groupName:` | `createGroupWithExternalID:groupName:handler:` |
| `0x1003DEA3C` | `deleteGroup:` | `deleteGroupWithExternalID:handler:` |
| `0x1003DEA60` / `0x1003DEB10` | `joinGroup:groupName:` / `partGroup:` | Social external-ID group operations with completion blocks |
| `0x1003DEBE4` | `showLobiView` | Constructs social view, sets default group info, `presentViewController:animated:completion:` |
| `0x1003DED30` | `dismissLobiView` | `dismissViewControllerAnimated:completion:` |
| `0x1003DEF68` | `messageCount` | Int field at self +348 |
| `0x100487410` | `NKNakamapViewController openChatWithGroupID:chatName:` | Dictionary construction then `openGroupWithParams:` |
| `0x100480DB8` | `ISNetworkOperation start` | Dispatches request work to a global queue; request/delegate layer, not the recovered GKMatch transport |

`Nakamap` metadata additionally names account setup, invitations, friends and social groups. `NakamapSBJson*`, request/response NSData and NSURLConnection metadata support bundled service functionality. Its full authentication protocol, endpoints and current availability were not reverse engineered. Lobi account identity, external group IDs and GameKit playerGroup are distinct representations until a caller proves a mapping.

## Independent check of previous addresses

Each site below was checked against this stage's hash-matched binary, not assumed from the earlier report. All lie in file-backed `__TEXT`; file offset = VA minus `0x100000000` for these sites.

| VA / file offset | Current finding | Classification |
|---|---|---|
| `0x1003DF09C` / `0x3DF09C` | Bytes `7ede0294`, `bl 0x100496A94` (`_objc_msgSend`). x1 is loaded from selref `0x1006999C0`, pointing to **`addSubview:`**; x0 is parent view, x2 the singleton's view | CONFIRMED |
| `0x1003DF0A0` / `0x3DF0A0` | Instruction after the BL; `orr w8,wzr,#1`, followed by `strb w8,[x22,#0x708]` | CONFIRMED static successor; its presence in the old crash stack is historical VERIFIED evidence |
| `0x1002298C4` / `0x2298C4` | `bl 0x1003DEFE0`, in function starting `0x100229870` | CONFIRMED |
| `0x1003DF100` / `0x3DF100` | Singleton then `getStatus`, tail-call to objc_msgSend | CONFIRMED |
| `0x1003DF134` / `0x3DF134` | Singleton then `messageCount`; sign-extends low 16 bits before return | CONFIRMED |
| `0x1003DF170` / `0x3DF170` | Converts caller's character buffer with `stringWithCharacters:length:`, then `setPAccountName:` | CONFIRMED operation; exact caller character-buffer contract remains INFERRED |

The initialization function `0x1003DEFE0` (adjacent-start extent `0xDC`) checks a global one-byte gate, zeros two 64-byte global areas, obtains the singleton/parent view and attaches its view, then writes the gate. “Lobi_Initialize” remains a descriptive research label, not an original recovered symbol.

```mermaid
flowchart TB
    G["Function 0x100229870"] --> A["0x1002298C0: account-name wrapper 0x1003DF170"]
    A --> I["0x1002298C4: initializer 0x1003DEFE0"]
    I --> V["Singleton parent.view and own view"]
    V --> U["0x1003DF09C: addSubview:"]
    U --> F["0x1003DF0A0: write initialization flag"]
    G --> S["0x100229994: status wrapper 0x1003DF100"]
    T["Historical crash: Thread 2 UIKit assertion"] -.-> U
```

The dashed edge is historical runtime correlation. No main-queue dispatch appears in the inspected initializer or the immediate call prefix. Static code does not establish that every invocation is on Thread 2, nor recover the complete scheduling chain. A later part of `0x100229870` calls `0x1004570DC` for GameKit peer information (`0x1002299C8` / `0x100229A00`), so the game routine touches both subsystems without demonstrating that chat is the packet transport.

## Historical device result preserved

**VERIFIED (prior tester report, not rerun).** [Phase 15-A](../../../docs/phases/research-phase15-online-guild-crash.md) records UIKit `SIGABRT` on Thread 2 and successful iPad Air (M2) production validation after skipping this one attachment. Room selection became accessible; room selection still led to a communication error. This was crash prevention, not multiplayer restoration. The stage's common baseline retains the original call and was not run or patched.

**UNKNOWN.** Current Lobi service availability; complete chat functionality; complete UIKit thread safety; whether any social group state gates a later game transition. These are separate questions from the confirmed GameKit send/receive boundary and from PPSSPP interoperability.
