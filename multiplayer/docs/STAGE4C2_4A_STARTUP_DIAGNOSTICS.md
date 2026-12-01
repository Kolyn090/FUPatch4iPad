# Stage 4C.2.4A: Native Network Startup Diagnostics

**Status:** implemented and tested on the host; self-reviewed with verdict PASS WITH NON-BLOCKING FINDINGS (§6) and accepted. Base: `a57d736`.

**Scope:** diagnostics only. There is no change to:
- socket configuration, binding, connection or timeouts;
- LAN validation;
- authentication, matchmaking or roster;
- UDP or retries.

No live experiment was run. The diagnostic IPA build that follows this stage is a local artifact under `multiplayer/local/stage4c2_4a/` and is not part of the repository.

## 1. First device run (4C.2.4, operator)

**What worked:**
- the app launched, `hooks=37`, and offline play worked;
- a missing configuration selected pass-through, and a valid one selected MHNet;
- the owner started.

**What failed:**
- Hall 24000 failed at once:

  ```
  adapter attempt=2 gen=1 … first=0 outstanding=1
  adapter attempt=5 gen=1 … first=-1 outstanding=0
  owner.joins started=0 withdrawn=0 refused=1
  owner.closes local_closes=1 terminal=1
  ```

- The game showed "No available Gathering Halls could be found."
- No local-network prompt appeared, and the app is absent from Settings > Privacy & Security > Local Network.

**Read-only analysis (accepted):**
- `local_closes=1` with `started=0` is only possible on the `start_failures` path (`native_owner.cpp`, `start_pending`).
- So a descriptor was opened inside `ControlSocket::start()` and closed by `fail()`, after the LAN interface re-check had passed.
- The candidates are the descriptor configuration, `bind()` to the configured local address, or an immediate `connect()` error.
- The failing operation and its errno were discarded when the socket was retired, so the log cannot tell these apart. This stage adds exactly that information.

## 2. Diagnostics added

| Record | Fields | Meaning |
|---|---|---|
| `owner.start_failure` | `gen op status errno records missed` + operation name | One record per failed startup attempt. `gen` is the failing generation and `op` the failing operation (table below). `status` is the MHNet `Status` value and `errno` the failing syscall's own errno, or 0 when no syscall failed. `records` is the total so far; `missed` counts attempts that failed between two monitor passes (only the latest is detailed) |
| `owner.refusals` | `blocked busy create start total` | The components of `owner.joins refused`, which keeps the aggregate; `total` equals it |
| `info` (at initialization) | `local_network_usage bundle_id bundle_id_prefix` | `local_network_usage`: 0 absent, 1 nonempty string, 2 present but empty or not a string. `bundle_id`: 0 equals `local.fupatch.mhfu.mhnet`, 1 differs, 2 absent. `bundle_id_prefix`: 1 if the runtime identifier starts with those bytes (a literal prefix check, see N1). Neither the identifier nor the text is logged |

**Startup operations (`op`):**

| `op` | Name | Where |
|---|---|---|
| 1 | `configuration` | Copying the adapter configuration (allocation failure) |
| 2 | `create` | `ControlSocket::create`: LAN policy, the interface check (`not_found` 16, `invalid_state` 9, `transport_failure` 28) or `Session` creation. `errno` 0 |
| 3 | `preflight` | LAN interface re-check in `start()`, before any descriptor exists. `errno` 0 |
| 4 | `socket_open` | `socket()` |
| 5 | `configure` | Non-blocking, close-on-exec or `SO_NOSIGPIPE` |
| 6 | `bind` | Explicit bind to the configured local address |
| 7 | `connect` | Initial non-blocking `connect()` (`status` 33 = `refused` for `ECONNREFUSED`, otherwise 28 = `transport_failure`) |
| 8 | `start_check` | Any other `start()` refusal (state, time, generation, clock) |

**Errno integrity:**
- The owner reads the failing operation from the `ControlSocket` trace before it retires the socket.
- Each trace entry stores the errno captured right after its own syscall. The cleanup close's errno, which also overwrites the socket view's error, cannot replace it.
- A preflight refusal is traced as `bind` without a descriptor, while a real bind always has one; that is how the two are told apart.
- This is tested with a connect failing with `ENETUNREACH` whose cleanup close then fails with `EIO`: the record keeps `ENETUNREACH`.

**Example lines** (host test; device values will differ):

```
owner.start_failure gen=1 op=7 status=28 errno=65 records=1 missed=0 "connect"
owner.refusals blocked=0 busy=0 create=0 start=1 total=1
info local_network_usage=1 bundle_id=0 bundle_id_prefix=1
```

The dylib version string is now `4C.2.4A-1`.

## 3. Files

| File | Change |
|---|---|
| `mhnet/include/mhnet/native_owner.hpp`, `src/native_owner.cpp` | `StartOperation`, `StartFailure`, `OwnerStats::start_failure_records` / `last_start_failure`; capture in `start_pending` (configuration, create, start) |
| `native/mhnet/mhnet_native.mm`, `mhnet_native_testing.h` | `owner.start_failure`, `owner.refusals` and `info` records (two new rate-limit channels, 31 of 32); version string |
| `mhnet/tests/native_owner_tests.cpp` | `start_failure_diagnostics`: eight injected failures (socket, configure, bind, connect, refused connect, create, preflight); errno preserved through a failing cleanup close; two generations |
| `native/mhnet/test/native_host_test.mm` | Startup-diagnostics scenario: record content, refusal breakdown, Info.plist flags for four dictionaries, privacy |

## 4. Results (macOS)

| Suite | Result |
|---|---|
| Native owner | 806 checks; ASan/UBSan and TSan clean |
| Native host | 384 checks; ASan/UBSan, TSan 2× |
| MHNet ctest | 24/24 normal and ASan/UBSan (`pdp_bridge_loopback` skipped in this sandbox) |
| Probe host | OK |
| Python | 211 tests OK (42 skipped) |
| iOS compile check | arm64 dylib builds to a scratch directory with no exports and the same dependencies. The existing 4C.2.3 dylib (`62050e78…`) and IPA (`c4dd42d7…`) are unchanged |

## 5. Limitations

- **Records can be skipped.** The records are written by the change-only monitor on hook threads (for example `update`, about 30 Hz). If several attempts fail between two passes, only the latest is detailed; `missed` counts the rest.
- **The errno is not interpreted.** It identifies the failing call; it does not say whether iOS local-network policy caused it.
- **`info` does not prove the prompt appears.** It shows whether the installed app still carries the usage description after re-signing. It cannot show whether iOS will offer the prompt.
- **A device run is required.** A rebuilt IPA and a device run, separately authorized, are needed to get the actual `op`/`errno`.

## 6. Review closeout

This was a **self-review** by the author of the changes, **not an independent audit**. Verdict: PASS WITH NON-BLOCKING FINDINGS. The reviewer reran, from fresh temporary build directories, the native owner suite (806 checks) and the native host suite (384 checks) under ASan/UBSan and TSan. The findings are documented only; implementation behaviour is not changed.

| ID | Finding |
|---|---|
| N1 | `bundle_id_prefix` is a literal byte-prefix check, not proof of a re-signing suffix. It requires no `.` separator, so for example `local.fupatch.mhfu.mhnetprobe` also gives 1 |
| N2 | The `create` refusal counter (`owner.refusals create`) includes configuration-copy allocation failures. Their `owner.start_failure` record reports `op=1` (`configuration`) |
| N3 | If an allocation failure prevents reading the `ControlSocket` trace, the record falls back to `start_check` with the socket view's errno, which may reflect the cleanup close rather than the original failure |
| N4 | `owner.joins` and `owner.refusals` are rate-limited independently, so adjacent summary records may represent different observation times. The underlying counters agree |
