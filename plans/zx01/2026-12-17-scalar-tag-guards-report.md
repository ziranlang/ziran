# Run-time-checked scalar calls + GUI benchmark window fix — zx04 lane, 2026-12-17

Continuation of the guarded-scalar native-call work (e95d4e97b round) and the
GUI benchmark repair for Practice/Breeze cold start.

## Guarded scalar calls: run-time argument tag checks (3779d997f, pushed)

`scalar_call` required a proven `ZX_NUMBER` fact for every argument, so any
call site whose arguments came from untyped loads (array elements, `any`
values) stayed fully boxed through `zx_op_CALL`. The emission now keeps the
live-target identity guard and adds per-argument run-time tag checks to the
branch predicate: known number facts stay unchecked, a proven non-number
keeps the plain ordinary call, and an unknown fact joins the guard with
`icmp eq tag, ZX_NUMBER` per argument. A mismatch takes the ordinary call,
whose full semantics include the callee's own type errors — nothing is
forged at the call site. Lua call sites are untouched (`ZX_OP_LUA_CALL` is a
separate surface). Rejected sites emit identically to before.

## Verification (paired clean archives, bench lock held)

before = `git archive HEAD` build; after = same archive + only the widening
hunks (byte-equal to the landed commit). Both compilers, same fixtures:

- Semantics: fib, scalar, float, depth (stack-overflow trap), trap
  (zero trap), debug (Lua debug hooks), dynamic-ts, dynamic2-ts, core-fib —
  portable and AOT outputs byte-identical to oracles/portable, traps exact,
  executor entry counts equal on the widening's own fixtures.
- The widened sites really run: `dynamic.ts` (array-element arguments,
  200k iterations) emits 3 tag guards + 3 direct calls (before: 0 guards,
  1 direct); `dynamic2.ts` adds rebinding dispatch, nested guarded calls
  and boundary payloads (±0, 1e308, ±inf) with 9 guards, 9 direct calls,
  all matching portable. One loop iteration stores a string so the
  fallback branch executes exactly once: AOT throws the same type error,
  `caught=true`, byte-identical output.
- Timing (9 alternating runs each, CPU 31): dynamic-argument kernel medians
  36.07→25.49 ms (1.415x, store-light shape), 108.0→96.5 ms (1.120x,
  store-heavy shape with in-loop fallback). Retained fib and core-fib
  kernels stay within run-to-run noise across three runs.
- Format: hunks clean under the pinned formatter; one pre-existing HEAD
  violation remains at the typed-call emit line (windows lane's region,
  flagged to that lane).

## GUI benchmark: Practice/Breeze pixel probe fix (885c81a3b, pushed)

Root cause (probe.py in lane scratch): Mesa's EGL/llvmpipe opens its own X
connection and creates a 10x10 InputOnly helper window before the app
creates anything; the harness attached to the first top-level CreateNotify
child — the helper — so every pixel probe failed (BadMatch, later
BadDrawable) and Practice/Breeze recorded no rows. session.py now attaches
to the first top-level InputOutput window, drops InputOnly candidates,
gates frame sampling on map state, re-syncs geometry after resize races,
reattaches after DestroyNotify, and backfills the map stamp from recorded
map events when the window maps before attachment.

Verified: five practice + two breeze sessions against the existing packages,
zero pixel failures, map stamped under both orderings, cold start
245–419 ms (practice) and 388–2142 ms (breeze), scroll/lesson phases
populated. The committed harness already gates sessions on successful
builds, so the historical `cannot read images/<app>.zx` rows cannot
reproduce from failed builds.

## Blockers for the publication run (item 2 completion)

The full 5-app harness run (snapshot + site asset) is blocked twice in a
row by other lanes' in-flight compiler hunks, not by this fix:

1. `modules/mesh/keys.ts` relative import `../mldsa44/keys` fails the
   strict-import check because the packages.c/modules.c working-tree hunks
   drop the `ziran/mldsa44` peer declaration from the build (mldsa44 is
   pinned and clean at 5c3d8fd0; mesh clean at 86eef9c). Reported
   independently in 3eaf0a947.
2. A later `src/zx/value.c` hunk (`zx_lua_sequence_length` implicit
   declaration) breaks `make build/ziran-compile` itself.

The 19:58 published snapshot remains the latest committed data; this lane
will run the full suite (sessions 8, current+baseline+web) as soon as the
tree compiles again, then publish snapshot + asset per the site pipeline.

## Handoff

- Landed: 3779d997f (scalar widening), 885c81a3b (GUI window attach), both
  pushed, no AI trailer. Verification drivers:
  /var/tmp/harmony/zx04-dynamic-pair-20261217/{pair.py,tests/} and the
  session verify driver referenced in the commit.
- ts-typed-compile landed their direct-argument gating (e7d605e53); the
  frontend path and this LLVM path remain independent layers.
- windows-target TypedText WIP still pending; my commit preserves their
  hunks unstaged (verified: worktree still shows llvm.c modified).
