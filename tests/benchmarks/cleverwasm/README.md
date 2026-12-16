# ZX04 AOT and cleverWASM JIT

The [Linux comparison](https://ziran-lang.org/benchmarks?compare=cleverwasm&platform=linux) reads the [latest measurements](../../../site/assets/cleverwasm-benchmarks-linux.json). Choose a workload group to see individual timings, expected values and unpaired results. The commands below run the whole suite into a new working directory. Keep intermediate checkpoints out of the website.

Run from the Ziran root on x86-64 Linux with the Ziran build dependencies, Python 3.11+, npm, curl, clang-19, Bash, GNU coreutils and util-linux. Use an empty scratch directory on an executable volume. Building the verified Clever compiler output and packaging the larger guests can take several minutes. `JOBS` controls parallel builds and untimed validation. Timed runs are always serial.

```sh
work="${XDG_CACHE_HOME:-$HOME/.cache}/ziran/cleverwasm/$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$work"
sh tests/benchmarks/cleverwasm/prepare.sh "$work"
python3 -B tests/benchmarks/cleverwasm/run.py "$work" --output "$work/report.json"
```

`prepare.sh` verifies the downloaded archives. The [ten core fixtures](https://github.com/cleverlang/clever-wasm/tree/cbfb4f91e87743de56dfb0b502912af7e0beee0c/bench_latest) come from the upstream workload generator. [wasm.fyi](https://github.com/wasm-fyi/wasm.fyi/tree/3756a7903f2264a7c1895a33ae2d6ef412fa23b8/corpora) supplies 152 more fixtures with hashes, arguments and expected results.

The cleverWASM host executes the original Wasm and verifies native compilation for every defined function. The Ziran compiler takes C99, so the benchmark first runs WABT wasm2c on the same bytes. The [adapter used on 16 December](https://git.waozi.xyz/ziran/ziran/src/commit/28cd7ea93f809fa50e9da048a79a7124a90a41b8/tests/benchmarks/cleverwasm) preserves the guest functions and replaces WABT's host glue with a single instance, linear storage and a timed export call. Use only these trusted inputs. ZX04 has no direct Wasm loader here. That revision does not implement general Wasm validation, trap semantics, NaN payloads, arbitrary unaligned accesses or equivalent host boundaries. Passing a checksum demonstrates agreement for that input only.

The current adapter selects a single memory representation for each module
at translation time. A module with floating-point loads or stores gets a
little-endian `DataView` over one `Uint8Array`. Integer and float accesses
share those bytes. Other modules keep C99 byte storage, accessing aligned
16-bit and 32-bit values in the caller. Odd halfwords use two bytes and
unaligned words span two adjacent slots. The module can grow
memory without changing representations. Float accesses use DataView methods
bound once per allocation and rebound after growth. These trusted fixtures do
not modify their prototypes. See the [matched float access comparison](../../../plans/zx04/suites/wasm-float-calls.md).
The adapter still requires trusted
input and does not implement general Wasm traps or NaN payload handling.
See the [21-workload measurements](../../../plans/zx04/suites/wasm-core.md)
and the [integer access comparison](../../../plans/zx04/suites/wasm-integer.md).

The harness verifies the compiler and runner hashes, compares the packaged image to the compiler output and checks its ZX04 header and byte length. Each package gets a separate execution profile. The report records the image and native library hashes even when a completed build fails validation. A translated case needs at least one compiled body and zero interpreted entries. The body count covers distinct image functions entered during validation, including the C99 adapter. It excludes the native runner and the aggregate counter for dynamically loaded code. Each measured pair starts fresh processes on the same logical CPU, reversing order across four pairs. Each process times three warmups and five samples with a monotonic clock. The ZX clock uses its Linux syscall interface. The cleverWASM host calls `clock_gettime` directly. The timed intervals include call and timing overhead. They exclude translation, compilation, process startup, module instantiation, output and validation. Every warmup and every measured call must match the expected i32. A process has a 15-second budget including startup and warmups.

The report retains every workload. Missing builds, unsupported operations, timeouts, non-native execution and wrong results remain unpaired. No time is imputed. Compare the median of each side's 20 measured calls and aggregate only complete pairs. A ratio above one for ZX04 time divided by cleverWASM time means cleverWASM was faster. These results describe this translation path on this machine. They do not rank the engines on other applications.

## Check the 65-workload comparison

The [latest report](../../../plans/zx04/suites/cleverwasm-returns.md),
[previous run](../../../plans/zx04/suites/cleverwasm-wide.md) and
[earlier run](../../../plans/zx04/suites/cleverwasm-recheck.md) use the original ZX04 inputs in manifest order. For each selected index the harness calls `build.package`, `run.check` and `run.measure` with the same settings as the full suite. The package step uses two workers. Validation and timing use one pinned CPU. The order of the engines depends on the original index and pair number, even when a batch contains only some of the inputs.

The schema 2 file records all 162 identities. Each attempt has a `measured` timestamp. An unattempted row has an empty build object and two empty sample arrays. `previous_error` records the original result, and `unavailable` is `unknown` for an unresolved interruption or `not_remeasured` otherwise. Neither status contributes a time. The original ZX04 report remains in `plans/zx04/suites/cleverwasm.json`.

```sh
python3 -B tests/benchmarks/cleverwasm/compare.py --zx04 plans/zx04/suites/cleverwasm-recheck.json
python3 -B tests/benchmarks/cleverwasm/compare.py --zx04 plans/zx04/suites/cleverwasm-wide.json
python3 -B tests/benchmarks/cleverwasm/compare.py --zx04 site/assets/cleverwasm-benchmarks-linux.json
python3 -B tests/benchmarks/cleverwasm/compare.py --zx04 plans/zx04/suites/cleverwasm-expanded.json
```

The latest report keeps the three checked `warmup_ms` separately from the
five `ms` samples. The first warmup measures the first export call in each
new process after loading and instantiation. `process_ms` covers the parent
call to `subprocess.run` through exit and output collection, including all
eight exports and cleverWASM JIT compilation. `build.phases_ms` records
wasm2c plus C99 adaptation, ZX04 compilation and native packaging in separate
monotonic wall-clock intervals. Package workers can overlap. No phase timing
contributes to the warm score. For each input, take the median of the four
first calls or four process times per engine before dividing. Aggregate the
65 ratios with equal weight using their geometric mean.

The validator checks the baseline digest, workload order, experiment settings, profiles and coverage totals. `common_before` and `common_after` describe the matched intersection. `lost` and `gained` identify changes in coverage. The site generator checks the report pins in `plans/zx04/suites/run-status.json` before combining the baseline and earlier follow-ups.

The [expanded report](../../../plans/zx04/suites/cleverwasm-expanded.md) adds
indices 17, 18, 19, 20, 21, 22, 25, 34, 37, 38 and 45 using the same frozen
binaries. Its `extension.fixed_sha256` pins the original 65-input file. Only
those eleven newly paired rows differ. Compare `common_after` with the
fixed measurements. Use `gained` to identify the additional eleven for their
own score. The website shows these rows separately. The combined coverage
is 76 of 162, and unpaired inputs stay outside both ratios.

## Compare with the original 60

The [16 December report](../../../plans/zx04/suites/cleverwasm.md) gives the results and the exact adapter revision used for that batch. Running `prepare.sh` uses the adapter from the current checkout.

```sh
python3 -B tests/benchmarks/cleverwasm/compare.py plans/zx04/suites/cleverwasm.json
```

The comparison reads the original ZX03 experiment from commit `09ebbe9a75a19d18b8a6eb901bd889a11ab7d06d`. It checks all 162 workload IDs, Wasm SHA-256 digests, arguments, expected i32 results and exports, as well as the host binary and experiment settings. It reports the new total separately from the intersection with the original 60 complete pairs. Lost and newly matched workloads are listed by ID. Each common workload has separate ZX and cleverWASM time ratios, so changes in the reference runtime remain visible. A current-to-original time ratio above one means the newer run took longer.

## Check the website report

Run `node tests/benchmarks/cleverwasm/test_site.mjs` from the repository root with the pinned npm dependencies and Chromium installed. Set `CHROMIUM` to override `/usr/bin/chromium`. This offline check recomputes the median and p95 ratios from the saved samples, compares all groups with the rendered page and checks that partial or interpreted runs cannot produce a score. It does not time any workloads.

## Static indirect calls

The [cleverWASM compiler](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/vm_compile.clvr#L496-L504) gives structurally identical function types a shared identifier. Its [executor](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/vm_exec.clvr#L363-L378) checks the table index, target and signature before calling. The [adapter](indirect.py) uses wasm2c's structural type keys and cross-checks the numeric parameter and result types against the C prototypes. It applies active element segments in order, including overlapping writes and explicit nulls.

For each requested signature, the adapter emits a C99 switch on the guest's runtime index. Only initialized slots of the matching type can call a guest function. Out-of-range, null and incompatible slots abort the process. This covers a single locally defined `funcref` table with constant offsets and local scalar targets. Imported tables, table mutation and multiple results are outside this path. A module can contain indirect calls without taking any of them on the benchmark input.

Run the focused checks with the pinned WABT tools on `PATH`. They translate small Wasm modules, build ZX04 images, check return values and traps, and verify rejection of unsupported table changes and invalid segment bounds.

```sh
make -s -j1 build/ziran-compile build/ziran-run
PATH="$work/tooling/node_modules/.bin:$PATH" python3 -B tests/benchmarks/cleverwasm/test_indirect.py
```

## Profiling byte access

Use `core/sieve` (index 1 in the pinned generator) to separate allocation costs from byte access costs. Inspect the [C99 lowering](../../../src/compiler/c99/lower.c) for unboxed dereferences and collect heap and execution counters in a separate process outside the timed runs.

```sh
ZIRAN_HEAP_PROFILE="$work/sieve-heap.json" \
ZIRAN_EXECUTION_PROFILE="$work/sieve-entries.tsv" \
  "$work/ziran-run" --config "$work/zx/1/app/launch.json"
```

The [cleverWASM optimizer](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/jit_x86_64_opt.clvr#L759) examines loop limits and memory offsets so it can move proven bounds checks outside a loop. For ZX, measure the cost of each byte load and store and check whether the compiler can keep the index and memory base in registers. Any such optimization must preserve bounds errors and account for memory growth. The timings alone cannot assign a share of the gap to each operation.
