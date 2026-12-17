# Native graphics completion wait — ordinary engine change

This inventory describes a shared native-engine improvement for the seven ordinary device profiles. It does not contain a browser distribution or networking assets.

The native command producer formerly polled its completion flag by repeatedly acquiring and releasing a mutex. A fixed 528-byte ARM64 helper uses a condition variable with that same mutex, checks the original predicate after waking, and broadcasts at the original completion boundary before unlocking. Separate handoff state, graphics command ownership, resolution, frame-rate settings and input patches are unchanged.

Initialization binds process-lifetime sidecar storage to the initial application-owned graphics object. Initialization failure retains polling. Subsequent incarnations cannot rebind the sidecar; completion notification remains available to outstanding enabled waiters. Forced controller replacement and clean in-process engine restart are unsupported.

The ordinary manifest embeds the verified helper and four guarded hook steps. Known previous ordinary profile hashes remain accepted upgrade sources. Expected output hashes change for all seven profiles. Applying to another deployment requires reviewing that deployment's existing manifest and engine support, rebuilding its own distribution, and verifying outputs; copying an unrelated prebuilt distribution is not part of this inventory.

Proposed files:

- `patches/mhfu-ios.json`: ordinary patch manifest, helper payload and profile hashes.
- `tools/asm/graphics_completion_wait.s`: source for the embedded helper.
- This explanatory document, proposed destination `docs/graphics-completion-wait.md`.

Offline qualification does not establish physical acceptance on every device. Battery-discharge savings are unmeasured; frame pacing, lifecycle and broader gameplay acceptance remain separate requirements.

## Measurements and physical acceptance

An operator-reported village-idle comparison on iPad Air M2 measured60.54 s/61,560 CPU samples/61.56 s sampled CPU time before the change and60.84 s/9,859 samples/9.86 s sampled CPU time afterward. Normalized sampled CPU-core utilization changed from101.7% to16.2%, approximately84.1% lower. These measurements came from the experimental MHnet build with no active multiplayer session; the optimization itself is shared native-engine code and does not require that runtime.

The operator reports normal gameplay on both optimized ordinary MHFU and MHnet on iPad Air M2. This is preliminary physical acceptance. All seven ordinary profiles are qualified offline, but this does not establish physical acceptance on every device. Actual battery discharge, quantified frame pacing/input latency, exhaustive lifecycle transitions and multiplayer regression acceptance remain pending. No equivalent reduction in battery consumption is claimed.
