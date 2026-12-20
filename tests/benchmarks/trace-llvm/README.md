# LLVM loop regressions

These checks compare complete program stdout against CPython, Node, and stock LuaJIT (Lua 5.1),
then run the same ZX01 image with `ZIRAN_ZX01_JIT=0` and with LLVM profiling twice.
They measure no time. `aliases`, `replay`, `calls`, `map_aliases`, `map_methods`, `effects` and
`debug_gc` require actual native entries and completed iterations; counters never imply that every
operation or callback compiled. Source files and binaries are hashed
before and after, and each image is checked after every run. A fresh output
directory preserves compiler logs, reference and runtime output, heap profiles,
and the final report, including failed checks.

`planned.c` directly invokes the LLVM generated ABI, independently of frontend
trace recognition. Its oracle is the existing portable scalar guard contract,
with explicit floor/not expectations and the signed-i32 remainder admission
contract. The numeric matrix compares every finite bit and the sign of zero;
NaN payloads are equivalent. It checks checked/plain arithmetic, comparisons,
truth, rejection of retired conversions, bit operations, shifts, floor operations and remainder,
parallel carried copies, live repeated aliased map slots, exact restoration of
the last map write, append capacity and numeric/type guard exits, filtered fork
arms with one iterator pull, interleaved map writes, positive/negative two-limb
wide sums and final replay terms. Every compiled slot is retired through the
runtime's real retirement function before replacement. The harness compiles
independent plans directly; the runtime's 32-attempt admission budget remains
owned by its caller and is not a limit on this standalone test process.

The Lua fixture explicitly forces collection and enables/disables a line debug
hook across warm loop calls. LuaJIT compilation of that function is explicitly
disabled only while the hook is active, so its line events are visible in the
actual LuaJIT reference. Ziran exercises its own hook invalidation.
The Python call fixture changes bound object and
callee identity and allocates through collection. These full-runtime checks
exercise normal invalidation and replay. The harness asserts cleared mapping
metadata after retirement; it never calls a retired address.

`map_aliases.js` uses real JavaScript Maps with repeated keys across batches and
late coercion that mutates an aliased slot. `effects.js` replaces methods and
callees around its arithmetic loop, then changes the active method from a late
coercion while allocating and retaining a captured root. Their results only
prove safety around native execution when their required native-entry check
passes. Generic caller admission failures remain failures, even when portable
and native-mode stdout agree with Node. The Python dictionary and call cases
remain independent required checks.

`map_methods.js` is a separate Map consumer with repeated get/set batches using
the same and distinct source/destination receivers and repeated keys. Late
`valueOf` calls mutate an aliased slot, replace own methods, and replace prototype
methods during that same consumer loop. Counting prototype accessors return the
original intrinsics and require every lookup to remain observable. It checks
method lookup order, restores
the methods, and checks detached methods, incompatible receivers and correct
borrowed calls against the unchanged Node source. Its native-entry assertion is
required; reference equality alone cannot pass it. Its workload contains no
unrelated arithmetic warm-up.

After the parent coordinates the runtime build, run from the canonical checkout:

```sh
MAKEFLAGS=-j1 JOBS=1 flock /tmp/zx01-perf.aI5Mzl3l/bench.lock \
  cc -std=gnu11 -O2 -D_GNU_SOURCE -DZIRAN_POSIX_RUNNER -DZIRAN_GUEST_LLVM \
  -ffunction-sections -fdata-sections -Isrc/zx \
  tests/benchmarks/trace-llvm/planned.c -Wl,--gc-sections -pthread -ldl -lm \
  -o /var/tmp/harmony/trace-llvm-planned
MAKEFLAGS=-j1 JOBS=1 flock /tmp/zx01-perf.aI5Mzl3l/bench.lock \
  python3 -B tests/benchmarks/trace-llvm/run.py \
  --compiler /absolute/frozen/ziran-compile --runner /absolute/candidate/ziran-run \
  --library-dir /absolute/candidate --harness /var/tmp/harmony/trace-llvm-planned \
  --output /var/tmp/harmony/trace-llvm-result
```

Use registered `desktop_run(project=ziran)` for both commands. The library
directory must contain the matching freshly built `libzxguest.so`. References
must be installed; `--lua` and `--node` select their exact executable paths.
`--cases` permits a focused rerun without substituting another implementation.
The harness requires Linux LLVM support, `loop_entry(code,0/1)`, and the
`ZxLoopCode.native/wide` mapping API; it has no old-emitter execution path.
It initializes through `zx_loop_open`, polls asynchronous jobs with a bounded
deadline, and joins/drains with `zx_loop_finish` before retiring and dropping the
worker. Synchronized wrappers call the actual LLVM compiler to test retirement
before readiness and successful publication after draining. During both jobs,
the original plan and temporary runtime pages are inaccessible, so borrowing
those addresses from the worker faults. This is an access/lifetime check, not
a claim that arbitrary embedded pointers can be detected by a test.
The explicit `--error-after-retire` child injects invalid IR into the actual
LLVM compiler after scheduling. It retires the pending job before releasing
the compiler and requires the real error to remain fatal at shutdown drain.
This fault injection never supplies a successful result or reference output.

The previously verified frozen async candidate **failed** four required
native-admission checks: Python `aliases` and `calls`, and JavaScript `map_aliases`
and `effects`. Their complete stdout agreed with the real references in portable
and both native-mode runs, but their native attempts, entries and iterations were
zero. In that snapshot, Python dictionaries used the C99 object/member dispatch
path, and JavaScript Map and effect loops used generic calls. Neither shape
reached the supported scalar plans. These checks remain required. Correct portable output is not proof of
native alias or effect safety, and the passing subset is not a full-suite pass.

The descriptor-inclusive `map_methods` fixture also **failed** its required native
check on both frozen `zx01-loop-llvm-async-20261217` and
`zx01-map-admission-20261217` candidates. Node, portable and both native-mode runs
agree exactly, including 120009 get and set accessor lookups, but all native
counters are zero. This consumer keeps separate source/destination parameters
even when their actual Map is the same. That first Map candidate's LLVM support was
limited to plans with the same map load/store operand; these results establish
portable semantics for this consumer, not native safety. Reports and the shared
frozen fixture are retained in
`/var/tmp/harmony/trace-llvm-tests-20261217/map-methods-final/`.

The fourth frozen Map candidate (`zx01-map-admission-4-20261217`) admits the
unchanged `map_methods` fixture. Each entry checks the actual intrinsic methods,
rejects accessor descriptors and own overrides, and proves that separate
source/destination captures hold the same Map before sharing its scalar slot.
Its full-suite verification recorded 84 and 85 native entries, completing
327150 and 331246 iterations, with exact Node stdout including all 120009 get
and set accessor lookups. Distinct Maps and modified methods keep their original
execution. The final replay still owns the last write and any coercion.
`map_aliases` now compiles one 74-byte kernel but recorded zero entries in both
runs. Its assertion and the Python aliases/calls and JavaScript effects
assertions remain failing. The full eight-case suite is not passing.
See the [Map admission report](../suites/trace-map-20261217.md)
for frozen inputs, complete process costs and separately measured entry spans.

The current verified passing subset is `replay`, `numeric`, `map_methods`,
`debug_gc` plus the direct
matrix/lifecycle harness and its fatal-error child. `numeric` has no required
native-entry assertion and reported zero attempts. Lua and replay genuinely
entered compiled code. To reproduce the subset after building the harness above,
with a fresh output directory and the actual LuaJIT CLI/library recorded:

```sh
MAKEFLAGS=-j1 JOBS=1 flock /tmp/zx01-perf.aI5Mzl3l/bench.lock \
  python3 -B tests/benchmarks/trace-llvm/run.py \
  --compiler /var/tmp/harmony/zx01-map-admission-4-20261217/candidate/ziran-compile \
  --runner /var/tmp/harmony/zx01-map-admission-4-20261217/candidate/ziran-run \
  --library-dir /var/tmp/harmony/zx01-map-admission-4-20261217/candidate \
  --lua /var/tmp/harmony/trace-llvm-tests-20261217/stock-lua \
  --reference-input /usr/lib/x86_64-linux-gnu/libluajit-5.1.so.2.1.1737090214 \
  --harness /var/tmp/harmony/zx01-map-admission-4-20261217/verify/planned \
  --cases replay numeric map_methods debug_gc \
  --output /var/tmp/harmony/trace-llvm-subset-new
```

Use registered `desktop_run(project=ziran)`. The candidate must also contain its
fresh, ABI-matching `zx-modules.so` provider for the Lua debug/GC case. The original
short replay source reported one attempt and zero compiled sites/entries; its
profile does not isolate why the result was not published. The source now
invokes the same `transform` function 32 times over the same data and prints the
same final result. This provides genuine workload for readiness without sleeps,
forcing compilation on the runtime thread, or an unrelated counter warm-up.
The original failure remains at
`/var/tmp/harmony/trace-llvm-tests-20261217/async-1/replay/report.json`.

The async profile's `compile_ns` sums completed worker spans, including cancelled
jobs. It excludes plugin loading and runtime-thread IR preparation. Complete
launch-to-exit measurements include both. The old synchronous profile used a
different timer definition, so these counters are not comparable total costs.

The separate `tests/benchmarks/python/run.py` matched benchmark retains its six
workload sources, sample protocol, resources, launch modes and provider setup.
Its metadata/parser and optional-library setup were updated for LLVM profiling
and loading; this suite does not replace that performance comparison.

`stock_lua.c` provides only a CLI entry into the actual stock LuaJIT library when
no interpreter executable is installed. Compile it against the parent-verified
LuaJIT headers and exact shared library, then pass `--lua /absolute/stock-lua`.
Record the library and consumed headers using repeatable `--reference-input`
arguments. The driver always hashes the actual Python, Node, and Lua executable
paths it runs. No reference source semantics are rewritten except replacing the
JavaScript `ziran` print import with a Node console print adapter.

`timing.c` is a test-only compiler-library delegate for the real generated ABI.
It leaves the actual LLVM compilation and mapping ownership intact and wraps at
most 64 immutable entry pointers with typed C functions. It records unadjusted
monotonic spans around actual generated calls. These spans exclude host guards,
Map slot lookup, portable execution and bookkeeping, and include clock/call
measurement overhead. They establish no whole-program steady-state speedup.
`timing.py` freezes both tool boundaries and unchanged Map fixtures, checks Node
and portable outputs, and runs seven alternating pairs of complete fresh
processes using the ordinary plugin. Separate profiling and instrumented runs
record actual entries; failed required native assertions remain failures even
when a complete-process timing is available. Compile time is never subtracted.
