# Shovey AOT performance: linear-memory ref table fix

Lane: Shovey AOT performance recovery (successor of agy-ziran-shovey-aot-performance).
Date: 2026-12-18.

## State on takeover

- Pre-fix capture attempt (B/shovey) was superseded: ZX 178.540s vs stock 2.665s
  rendered median, GDB sampled `zx_memory_free+262` rebuilding the entire linear
  memory ref table on every small free.
- Assigned memory.h fixer was quota-locked with zero work; takeover agreed in
  coordination. `claude-ziran-shovey-memory-fix-2` independently confirmed both
  root causes and gave the pre-fix baseline: reuse() = 402.8 ms.

## Fix (commit 617422222)

- `src/zx/memory.h`: byte-granular marker scan for small ranges (markers live at
  arbitrary byte addresses; the word-grained scan missed unaligned references —
  this is what failed tests/runtime/memory.c at HEAD).
- Local deletion instead of full-table rebuild: Knuth Algorithm R backward-shift
  erase, correct for chains wrapping past the table end.
- Small copies collect from the block's own markers instead of a full table walk.
- Word reads clamped before the end of the linear memory array.

## Verification

- tests/runtime/memory.c: collisions (wrapped chains, unaligned drops), boundary
  (unaligned/overlapping copies, end-of-memory drop and copy), reuse benchmark —
  green at -O2 and under ASan/UBSan.
- 5000-round model-checked stress under ASan/UBSan clean (work/aot-perf/stress.c,
  untracked).
- reuse() 402.8 ms → 0.7 ms (~600×).
- AOT cache key: already covers the header — host_abi() hashes every .h/.inc/.def
  under src/ recursively (run_image.c:139), so the header change invalidates stale
  sidecars. Confirmed empirically by the diagnostic sidecar digest.

## One-pair diagnostic (post-fix, 2026-12-19 00:1x)

- ZX full run 12467.6 ms (pre-fix 178540 ms, 14.3x), LÖVE 2361.1 ms,
  launch-to-exit 0.189x. Zero interpreted calls, 138942985 compiled calls;
  pair validated with identical checkpoints. Retained scratch
  shovey-benchmarks-vrjyr2p3; report B/diag-post-fix.json.
- AOT sidecar rebuilt for the run — cache-key invalidation confirmed live.
- Machine carried xmrig/tari load (load ~27) during both sides; ratio still
  indicative, absolute numbers not comparable to quiet-host references.
- Next hot spots: sampled CPU replay of the kept player+image
  (work/aot-perf/profile_replay.py, fresh runs/diagnostic scratch via
  B/shovey-profile symlink; game string from scenarios[0].runs.zx[0]).

## Capture

Seven-pair rendered + campaign + phase capture to B/shovey-fixed under
/tmp/zx04-perf.aI5Mzl3l/bench.lock, then verify.py + test_site.mjs, hashes and
results reporting. Queued behind the other lanes' bench jobs.

## Parity regression diagnosed (2026-12-19 04:2x)

- Final sequence: compiler no-op, player 04:12, parity 04:15 passed
  (SEMANTIC GAME MATCH) but solve 88606 ms / load 19010 ms vs the 02:24
  gc-verify run 3665 / 4026 ms at identical compiled entries (66.87M) and
  identical allocation profile (4.87M objects, 60 collections). Capture
  phase died waiting on the lock at 04:17:05 with the old session teardown
  (unmanaged orphan, stdout /dev/null, no harmony command record); waiting
  receipt B/shovey-fixed/capture.json preserved; stale freeze marker
  archived (source-freeze/archive/shovey-aot-capture.killed-0417).
- CPU-sampled replay of the same player
  (gc-replay/runs/diagreg-042445, semantic match, 33015 samples over
  ~132 s launch-thread CPU): host ziran-ui 95% (baseline 37%), program.so
  4% (baseline 51%). Unresolved host samples resolved against a same-tree
  unstripped rebuild: zx_trace_run 59.2%, zx_i32.isra 25.2%,
  zx_typed_load/store 8%, zx_get_name 3.0%, zx_loop_job_drop 2.2%,
  planner + lua entry steps ~0.5%.
- Mechanism: AOT'd loops call zx_ir_backedge (compiled.c, hook predates
  the WIP) -> zx_native_trace -> zx_trace_batch. The trace/loop WIP
  (loops.h/scalar_trace.h/trace_batch.h/trace_lua.h, owned by the Lua
  loop lane) made the batch engage typed loops, so compiled iterations
  are replaced by host-executed steps ~25x slower than native. Uniform
  per-update slowdown; GC and entry counts unchanged.
- Resolution: evidence + proposed gate (AOT frames decline step-trace
  batches; progression closed-form only) reported to the Lua loop lane.
  After their fix lands I re-run the sampled parity replay; verified
  improvement reported to the coordinator before any new capture.
