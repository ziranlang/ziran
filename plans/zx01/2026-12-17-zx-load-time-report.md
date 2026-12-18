# Launch without re-verification — zx-load-time lane, 2026-12-17

Owner ask (verbatim): "why is there a verifer after the zx image????? that
makse everyhing slower" — with "no falablc", "for maxmim prefmaen". The ZX01
loader checked all 111 verification rules on every launch, decoding every
function eagerly; Diary paid 127 ms (gdb-timed) per launch and Breeze ~935 ms.
The checks are right; paying them on every launch is not. Launches now pay
them once.

## Design (one rule, no fallbacks)

- Launch entry points (`ziran-run`, installed applications) map the image
  read-only and keep the mapping resident for the runtime's lifetime
  (`zx_load_image_fd`/`zx_load_image_file` → `zx_load_resident*`).
- Each non-initializer function records where its wire body starts
  (`ZxFunction.body`) and skips decoding; its header (module, name, arity,
  parameters, signature, result) still parses so exports, signatures and
  imports resolve exactly as before. Initializers decode eagerly — library
  probes and `zx_image_is_library` read their code.
- A function's body decodes the first time it runs (`zx_lazy_function` in
  the two call paths, `run_closure` and `zx_frame`): a CAS gate elects one
  decoder, which runs under its own protection frame
  (`zx_protected_lazy_decode`) so a failed decode releases the gate and
  re-raises through the caller; waiters spin only for the short,
  guest-code-free decode.
- Resource payloads alias the mapping instead of being copied; disposal
  releases the mapping (`zx_image_release`) instead of freeing copies.
- Verification is paid once, at the trust boundary, not per launch:
  - `ziran install` inspects the staged artifact (a full checked decode)
    before recording its sha256 in install.json.
  - A direct launch hashes the mapping (sha256) and consults
    `<apps root>/verified/<sha256>`; a first launch runs the fully checked
    decode and records the digest only if it passed; later launches skip the
    checks and decode on first call. The store lives under the application
    root, the same trust domain as install.json, and the hash and the load
    read the same mapping, so a file swapped between the two would fail the
    digest comparison.
- Compiler inspection, module loads, ahead-of-time builds, tests, embedded
  `zx_load`/`zx_load_file` callers and downloaded guests keep the fully
  checked eager load, byte for byte (`zx_load_image` with a layout forces
  the checked eager decode and releases the mapping).
- Trusted decodes keep every bounds read (`word`, vector limits, instruction
  headers) and every unconditional decoder error, so a malformed body still
  fails cleanly; only the redundant error branches (`require03`) skip. An
  unknown opcode still errors unconditionally.

## Measured (private driver, ZIRAN_APPS_ROOT=/tmp, warm, same machine)

| Image | before (checked eager) | after: first launch (checked) | after: later launches (trusted) |
| --- | --- | --- | --- |
| Diary 11.9 MB, 10,969 functions | 52.8 ms | 17.7 ms | 14.5 ms |
| Practice 45.3 MB, 11,652 functions | 73.4 ms | 13.2 ms | 11.9 ms |
| Breeze 62.4 MB, 23,082 functions | 66–70 ms | 28.0 ms | 27.5 ms |

Earlier profile split for Breeze (before): functions ~50 ms, resources
8–13 ms (38 MB copied), strings 3–11 ms. Now the whole launch load is
~27 ms, of which ~25 ms is the sha256 of the 62 MB mapping — the one cost
the trust check must pay. All resources alias the mapping (zero copies);
10/10, 87/87, 188/188 verified by the driver.

Corruption check: one flipped byte in counter.zx fails with a clean
`ZX01 misplaced terminator at byte 2008`, exit 1, and records no digest.

Smoke: counter.zx launched twice on a private Xvfb; first launch recorded
its digest (marker sha256 matches the image), second launch ran from the
trusted path; both ran the full 8 s session.

## Regression found by the lua gate, fixed in the same change

Undecoded functions have no code yet, and the Lua debug library reads
bodies: `debug.getupvalue`/`setupvalue` returned nil and `getinfo`'s
`activelines` came back empty for functions that had not run. `debug.c` now
decodes on demand before reading debug info (`decoded_function`), and
`reload.c`'s state transfer decodes the old body the same way — both no-ops
for eager loads. coverage:typescript, coverage:javascript and coverage:lua
all pass (2144/2144, 256/256, 271/271); coverage:lua caught the regression.

## Gates

- `make check` (BUILD_DIR=work/zx-load/build): pass, exit 0 (run twice —
  once on the loader change, once after the lua debug/reload fix).
- App builds link on every target (Main's gate): the compiler's app-build
  source list (src/compiler/build.c) linked load.c without the new
  verified.c, breaking every native/Windows/Android app build; fixed in
  7a349f769 — and that commit's rewrite accidentally dropped execute.c
  from the same list (caught immediately: hello --target native failed on
  zx_interpret/zx_native_trace), restored in 07041b484. Verified: hello
  native from a clean `git archive` export and from the tree, Breeze
  native from the tree (63.9 MB exe), zx-reader.wasm rebuild, and the
  Windows runner — where two more pre-existing breaks surfaced and were
  fixed: runner.c's Windows branch missed the image.h include
  (6fd9464eb), and the ziran-run.exe rule linked services.c twice — its
  own listing plus tools/runner/sources.py's host-module entry — dead
  since Dec 11 (74465cec0). The Windows app-build target itself rejects
  apps without a native window provider (hello/breeze both refuse with
  "requires a native window provider"), so the exe link proof stands in
  for it.
- Windows cross-build of ziran-compile.exe: caught a real bug the native
  gates missed — mingw-w64 ships no `sys/mman.h`, so the installed-app
  mapping in apps.c failed to compile. Fixed with an `unmap_image` helper
  (`zx_windows_map_file`/`UnmapViewOfFile` on Windows, the same pairing
  runner.c and load.c already use; mmap/munmap elsewhere). The full
  ziran-compile.exe still fails in pre-existing src/compiler/llvm.c
  (open_memstream undeclared on this mingw; proven identical on HEAD's
  llvm.c) — another lane's target.
- coverage:typescript, coverage:javascript, coverage:lua: 2144/2144,
  256/256, 271/271.
- Diary/Breeze/Practice builds and private-display launches: the first GUI
  harness pass failed to BUILD diary/practice/breeze/account-forms with the
  working-tree compiler: `ZX01 invalid linked direct call to function 8765
  integer (arity 3, 3 operands, module 18 …)`. Attribution: src/compiler/
  lower.c and src/compiler/source.h have uncommitted edits (modified 21:02,
  after the last compiler commit b153fdade at 20:38); building the same
  diary source with a compiler from a clean `git archive` of the committed
  state (fbadd7eed) succeeds, exit 0. The compiler WIP is another lane's;
  not a regression from this change. The harness rerun against the
  committed compiler builds ALL five apps (`build_failures: []`) and
  measures: counter 48.1 ms, account-forms 88.8 ms, diary 85.6 ms cold
  start to first visible pixel (median of 4 sessions, CPU pinned 31, bench
  flock held). Practice and breeze sessions failed on the harness's pixel
  probes under the loaded machine (BadMatch on GetGeometry; frames at
  ~102 ms p50 on llvmpipe); a manual launch of the harness-built breeze
  package runs the full 8 s cleanly, and the same `cannot read
  <images>/<app>.zx` failure appears in a 17:32 diary session log that
  predates this change — a pre-existing harness race, not this work.
- Cold-start measurement coverage: counter, account-forms and diary have
  harness medians (48.1/88.8/85.6 ms); practice and breeze do not —
  across three harness runs (gui2 4 sessions, gui3 2 sessions each) the
  pixel probe that DEFINES the metric dies with X BadMatch on these two
  apps' screens under Xvfb/llvmpipe, so the harness records no samples
  (gui3-report.json: samples [], median null). Desktop runs of the same
  packages stay alive the whole session — this is a measurement gap, not
  an app crash. The loader-side numbers for these two images come from
  the private driver instead (Practice 11.9 ms, Breeze 27.5 ms load).
  The harness breeze image sha (601adb80…) matches the clean-compiler
  build byte for byte.
- Android build of Breeze: green — the debug APK built from the working
  tree (`build/breeze.apk`, exit 0, NDK + gradle clean). The insets lane
  reports the same link from a `git archive` tree failing with
  `duplicate symbol: zx_register_service_flush` (117.o vs 188.o).
  Reproduction from a clean archive tree: the duplicate class reproduces
  (`zx_rpc_revision_reply`, modules/rpc/reply.c under BOTH
  `work/zx-load/arch2/ziran/…` and the real
  `/mnt/storage/Projects/ziran/…` checkout in one image build), caught
  by the compiler's C99 frontend (src/compiler/c99/lower.c
  linked_function), and persists with a fully archive-local layout —
  the real-tree path is computed at runtime by package/module
  resolution, not stored anywhere greppable (lock, manifests,
  native.json, caches all clean of absolute paths; ZIRAN_ROOT unset;
  subrepo gitdirs relative). Not caused by this lane's commits
  (build.c's list is d->root-relative). Practical route: the
  canonical-checkout Android build links green, so app lanes can build
  from the checkout; the root-cause hunt goes to the zxpm/compiler-c99
  owner with the one-command repro.
- GUI cold start split for Main (Diary, the 17.2 s follow-up): total
  85.6 ms to first visible pixel. Image load (open, map, sha256, header
  walk, eager-initializer decode) is 14.5 ms — about 17% of cold start.
  The remaining ~71 ms is process spawn, zx_initialize running the 209
  init functions plus provider setup, first render, font setup and the
  X11 create/map/paint — not loader work. Steady-state frames on Xvfb are
  ~102 ms p50 (llvmpipe, no GPU), which is also why the scroll probe
  flakes; that render pipeline number belongs to the UI/render lane. The
  TS lane's Diary fix landed (b153fdade); with it and a quiet machine the
  17.2 s startup is gone.

## Moto SEGV attribution (breeze-insets lane's crash, not this change)

The insets lane's fresh validator-passing image still SEGVs on the Moto
inside `zx_mesh_start_account_operation` with clobbered argument registers.
Same breeze source, two compilers: committed compiler at HEAD (clean
`git archive` export) → sha256 `601adb80…`, 33,982,184 bytes; the shared
`build/ziran-compile` (rebuilt 21:47 from the working tree, which carries
uncommitted `src/compiler/lower.c` + `source.h` since 21:02) → sha256
`fd43ab33…`, 33,980,448 bytes. `inspect --graph` block-level diff: 8099 of
23089 functions differ. The WIP adds cross-module direct-call lowering
(`direct_callee`/`direct_arguments` with `TYPED_UNBOX`, `direct_ready` in
lower.c/source.h) that reshapes most call sites; the crash shape is a
boxed-vs-unboxed ABI mismatch on a rewritten call. The clean image
(`work/zx-load/breeze-clean.zx`) went to the insets lane for the decisive
reprobe. Radius: every `./ziran` build since 21:47 emitted WIP-lowered
images. This lane's load measurements are unaffected — the two images
differ by 0.005% in size and load cost depends on layout, not call
encoding; the app-link gates build with the committed compiler by
construction (clean archive).

## Handoff

- Landed as 53fd43381 + fbadd7eed (Waozi, no AI trailer). The TS lane's
  b153fdade accidentally committed this lane's in-flight protect.c and
  runtime.h hunks, which broke clean checkouts of master until the rest of
  the change landed; verified with a from-scratch `git archive` build of
  ziran-compile, ziran-run and zx-view.so before notifying Main and
  zx01-republish. Follow-ups: 7a349f769 + 07041b484 (app-build link
  list), 6fd9464eb (runner image.h), 74465cec0 (Windows runner dedupe),
  35a1ddd7f + deployment (site).
- The ZX01 spec page lane is closed; scripts/site_zx.py intro and the
  verification section now say the checks are paid once at install or first
  launch and later launches decode from the mapping. Regenerated with the
  site pipeline recipe from the zx01 lane report, not hand-edited.
- docs/architecture.md "ZX images" states the same rule.
