# Stage 3A focused call graphs

All addresses are unslid VAs for [this binary](BINARY_IDENTITY.md). Solid arrows below denote inspected direct calls, selector dispatch or explicit queue data flow; framework-internal edges are labeled. Dashed arrows are **INFERRED proposals**, not discovered binary calls. This is a scoped graph; absent edges do not prove global absence.

## Game data send and receive

```mermaid
flowchart TB
    GS["0x10035F1A8: game datagram facade"] --> WS["0x100456D44: destination string or all players"]
    WS --> H["0x100455F7C: type 0, port and payload"]
    WS --> US["0x1004558DC / 0x100455994: mode 1"]
    TS["0x10035F2E4: game reliable-send facade"] --> TW["0x10045701C: ObjC bridge"]
    TW --> TM["0x100456228: virtual socket gate"]
    TM --> H1["0x100455F7C: type 1, port and payload"]
    US --> K["GKMatch sendData APIs"]
    H --> US
    H1 --> K
    K -->|"framework delivery, implementation uninspected"| RX["0x100453A4C: didReceiveData callback"]
    RX --> UQ["Type 0: recvDataUDP"]
    RX --> TQ["Type 1: recvDataTCP"]
    RX --> CQ["Type 2: recvDataCon"]
    UQ --> UR["0x100453F34: copy payload, sender, port"]
    UR --> UW["0x100456E44: receive bridge"]
    UW --> GR["0x10035F154: length and status mapping"]
    TQ --> TR["0x100456374: match slot, copy payload"]
    TR --> RW["0x100457078: receive bridge"]
    RW --> RF["0x10035F2AC: length and status mapping"]
    CQ --> CR["0x1004540D4: receiveCon:"]
```

The two send paths build envelopes before dispatch; these arrows represent execution/data dependencies, not a claim that the builder sends anything itself. The connection-control path additionally uses `0x100455E00` / `0x1004560C0` → `0x100455A18` → GKMatch mode 0. Detailed conditions and queue ownership: [NETWORKING.md](NETWORKING.md).

## Initialization and matchmaking

```mermaid
flowchart TD
    G["0x100217CE8"] -->|"BL at 0x100217E54"| A["0x100456980: authentication bridge"]
    A --> AU["0x1004528A4: authenticatePlayer"]
    AU --> AH["0x10045293C: handler; framework-invoked"]
    U["0x100228AF8 / 0x100351DD8"] --> UP["0x100456B5C: update bridge"]
    UP --> ST["0x100454684: native state machine"]
    ST --> MM["0x100452D1C: matchMaking:"]
    MM --> MQ["0x100452F5C: main queue block"]
    MQ --> GK["GKMatchmaker findMatchForRequest"]
    GK -->|"completion callback"| MC["0x100452FE4: match and error handling"]
    MC --> MT["GKMatch plus GameCenterSupport delegate"]
    ST --> AD["0x1004532C4: matchAdditional"]
    ST --> CA["0x100455D38: matchCancel"]
```

`0x100454684` references `matchMaking:` at selector loads `0x100454DFC` and `0x100455330`. Its full switch/state transition graph remains UNKNOWN. Block pointers identify callback targets; they are not ordinary direct BL edges. Actual authentication and matchmaking outcomes were not tested.

## Lobi and potential replacement

The independently checked [Lobi/crash graph](LOBI.md#independent-check-of-previous-addresses) connects `0x100229870` to account setup, view attachment and status access. It does not connect Lobi to the recovered GKMatch packet callbacks.

```mermaid
flowchart LR
    G["Existing game facade / opaque payload"] --> N["Current native wrappers and GameKit state"]
    G -.-> B["Proposed ABI bridge: preserve status, identity, lifetime"]
    B -.-> M["Proposed MHNet control and data services"]
    M -.-> P["PPSSPP legacy LAN P2P"]
    C["Unknown game payload equivalence / translation"] -.-> B
```

All MHNet/PPSSPP edges are hypothetical. Removing a UIKit attachment or swapping a service hostname cannot establish this data/lifecycle bridge.
