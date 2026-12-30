# ZX01 AOT and cleverWASM JIT

The [Linux comparison](https://ziran.run/benchmarks?compare=cleverwasm&platform=linux) reads the [latest measurements](../../../website/site/assets/cleverwasm-benchmarks-linux.json). Choose a workload group to see individual timings, expected values and unpaired results. The commands below run the whole suite into a new working directory. Keep intermediate checkpoints out of the website.

Run from the Ziran root on x86-64 Linux with the Ziran build dependencies, Python 3.11+, npm, curl, clang-19, Bash, GNU coreutils and util-linux. Use an empty scratch directory on an executable volume. Building the verified Clever compiler output and packaging the larger guests can take several minutes. `JOBS` controls parallel builds and untimed validation. Timed runs are always serial.

```sh
work="${XDG_CACHE_HOME:-$HOME/.cache}/ziran/cleverwasm/$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$work"
sh tests/benchmarks/cleverwasm/prepare.sh "$work"
python3 -B tests/benchmarks/cleverwasm/run.py "$work" --output "$work/report.json"
```

`prepare.sh` verifies the downloaded archives. The [ten core fixtures](https://github.com/cleverlang/clever-wasm/tree/cbfb4f91e87743de56dfb0b502912af7e0beee0c/bench_latest) come from the upstream workload generator. [wasm.fyi](https://github.com/wasm-fyi/wasm.fyi/tree/3756a7903f2264a7c1895a33ae2d6ef412fa23b8/corpora) supplies 152 more fixtures with hashes, arguments and expected results.

The cleverWASM host executes the original Wasm and verifies native compilation for every defined function. The Ziran compiler takes C99, so the benchmark first runs WABT wasm2c on the same bytes. The [adapter used on 16 December](https://git.waozi.xyz/ziran/ziran/src/commit/28cd7ea93f809fa50e9da048a79a7124a90a41b8/tests/benchmarks/cleverwasm) preserves the guest functions and replaces WABT's host glue with a single instance, linear storage and a timed export call. Use only these trusted inputs. ZX01 has no direct Wasm loader here. That revision does not implement general Wasm validation, trap semantics, NaN payloads, arbitrary unaligned accesses or equivalent host boundaries. Passing a checksum demonstrates agreement for that input only.

The current adapter selects a single memory representation for each module
at translation time. A module with floating-point loads or stores gets a
little-endian `DataView` over one `Uint8Array`. Integer and float accesses
share those bytes. Other modules keep C99 byte storage, accessing aligned
16-bit and 32-bit values in the caller. Odd halfwords use two bytes and
unaligned words span two adjacent slots. The module can grow
memory without changing representations. Accesses use DataView methods
bound once per allocation and rebound after growth. The C99 adapter uses
`ZX_BUILTIN_BIND` directly. A C99 image can have DataView methods without
JavaScript's `Function.prototype.bind`. The mixed-access regression in
`test_bits.py` checks unaligned doubles, integer reads, memory growth and
single-precision stores into the new page. These trusted fixtures do not
modify their prototypes.
The adapter still requires trusted
input and does not implement general Wasm traps or NaN payload handling.

The harness verifies the compiler and runner hashes, compares the packaged image to the compiler output and checks its ZX01 header and byte length. Each package gets a separate execution profile. The report records the image and native library hashes even when a completed build fails validation. A translated case needs at least one compiled body and zero interpreted entries. Native bodies may still call generic runtime helpers; compilation coverage alone does not establish efficient typed operations or memory access. The body count covers distinct image functions entered during validation, including the C99 adapter. It excludes the native runner and the aggregate counter for dynamically loaded code. Each measured pair starts fresh processes on the same logical CPU, reversing order across four pairs. Each process times three warmups and five samples with a monotonic clock. The ZX clock uses its Linux syscall interface. The cleverWASM host calls `clock_gettime` directly. The timed intervals include call and timing overhead. They exclude translation, compilation, process startup, module instantiation, output and validation. Every warmup and every measured call must match the expected i32. A process has a 15-second budget including startup and warmups.

The report retains every workload. Missing builds, unsupported operations, timeouts, non-native execution and wrong results remain unpaired. No time is imputed. Compare the median of each side's 20 measured calls and aggregate only complete pairs. A ratio above one for ZX01 time divided by cleverWASM time means cleverWASM was faster. These results describe this translation path on this machine. They do not rank the engines on other applications.

## Refresh the published inputs

The [current capture](../suites/cleverwasm-current-20261217.md)
pairs 76 of 162 workloads: the fixed 65 plus eleven additional inputs. Source
changes do not refresh saved measurements. Keep older raw reports as provenance;
compare historical measurements only on their matched input intersection.

The [refresh driver](refresh.py) rebuilds the canonical compiler, runner, every
selected ZX01 image and native package. It does not reuse older ZX artifacts.
`retained` is a completed preparation directory containing `cases.json`, the
original Wasm files, the three verified archives, `clever-jit` and WABT 1.0.39.
Use a new output directory that does not already exist.

```sh
python3 -B tests/benchmarks/cleverwasm/refresh.py \
  --inputs "$retained" --work "$new_capture" --cpu 31 --memory-mib 4096 --adapter-transition
```

If the original preparation directory is unavailable, prepare all inputs in
a new empty directory. Schedule the reference host build separately. Its
upstream compiler can consume over 6 GiB during verification alone, before
`refresh.py` starts. The two commands skip the SDK and guest builds that
`refresh.py` performs itself. The refresh verifies the
three archive hashes, host hash, WABT version and all 162 workload identities
before compiling the SDK.

```sh
mkdir "$retained"
sh tests/benchmarks/cleverwasm/prepare.sh "$retained" --inputs-only
sh tests/benchmarks/cleverwasm/reference.sh "$retained"
```

The default attempts the same fixed 65 and eleven additional inputs. To make a
fresh attempt at **every one of the 162 original inputs**, add `--all` and use
another new directory:

```sh
python3 -B tests/benchmarks/cleverwasm/refresh.py \
  --inputs "$retained" --work "$new_full_capture" --cpu 31 --memory-mib 4096 --all --adapter-transition
```

Full mode first records the fixed 65, then the eleven additional inputs, then
the other 86. It keeps `fixed.json` and `expanded.json` as separate checkpoints
and writes `full.json` after all 162 attempts. Each selected input gets a new
translation, image, native package, execution diagnostic and four fresh timing
pairs under the same build and runtime budgets. Only verified upstream Wasm,
archives and reference tools are reused. An input needs no successful historical
build to be attempted: its new adapter hash is recorded, and any known prior
adapter hash must still match by default.

The December reports predate the bound DataView methods, quiet NaN decoding
and host-call changes. `--adapter-transition` checks the exact two historical
reports, WABT executable and four adapter files against the reviewed SHA-256
values in `refresh.py`. Every changed guest records both source digests and
the reason. The original Wasm bytes, arguments, expected outputs and timing
protocol still have to match. Timing changes include the adapter changes.
A resumed capture verifies the same transition and external host, if selected.

Failed builds retain their available source,
diagnostic and profile hashes alongside the files and error. No older timings
fill a missing or failed attempt.

Add `--external-calls` to a fresh `--all` refresh command to enable the two explicit
`calls/host-to-wasm` and `calls/wasm-to-host` contracts. The driver builds
`zx-host.c` with the ordinary production runner sources and flags, replacing
only the CLI main. It freezes the native host, compiler identity, recipe and
transitive source/header inputs in `external-host.json` and
`external-host-inputs/`. This extends the initial source capture window through
the host build. It leaves existing captures unchanged.

For these two cases the guest has no timing loop. A fresh embedding process
loads the actual AOT package, initializes once and times eight public `zx_call`
invocations with the original argument. The imported identity is a native
callback in that process. Every warmup and sample must report exactly the
expected callback count. A separate execution profile must show eight entries
to the exported wrapper, zero interpreted entries and the exact total callback
count. For a static `w2c_guest_` function without a separate ABI copy, the graph
must prove that the export converts the incoming argument, calls the typed
wrapper exactly once and returns its converted result. That wrapper must pass
its argument directly to the original guest and return the result. The report
keeps zero frame counts for inlined functions. Partial entry counts, ambiguous
bodies and unproven call paths invalidate the measurement. The execution
contract binds the host hash, Wasm hash, export, argument and sample settings;
the checked graph is bound to the same image. The same four alternating pairs,
three warmups, five scored samples and 15-second runtime deadline apply.
Without this explicit option the adapter refuses external-call fixtures.

Run through the managed project command service and shared performance lock,
with `MAKEFLAGS=-j1` and `JOBS=1`. The refresh preserves the pinned CPU and
experiment settings. The default task memory allowance is 4 GiB. Admission
requires 2 GiB of available host headroom beyond the selected allowance and
4 GiB of free scratch storage. For the full corpus, allow `--memory-mib 7168`
when resources permit. The [December capture](../suites/omega-20261226/cleverwasm.md)
needed more than 4 GiB to package the SQL parser. `--memory-mib`
also enforces a sampled aggregate RSS allowance for the refresh driver and its
managed compiler/runner descendants, including simultaneous descendants. A
procfs watchdog runs on another permitted CPU; children retain the caller's
affinity and timed pairs remain serial on the requested CPU. The RSS sum counts
shared pages per process. Sampling every 50 ms can miss short peaks and can
overshoot the allowance; this is not a hard kernel memory limit. Over-budget
commands are terminated as isolated process groups, with observed descendants
also cleaned up. Image compilation keeps its 45-second timeout, AOT packaging
600 seconds, and each runtime process 15 seconds. Timeout cleanup permits at
most three seconds before killing surviving descendants. Phase, actual exit
status, bounded stderr tails, sampled peak, limit and resource failures are
retained in per-command/per-workload diagnostics, `command-resources.jsonl` and
`resource-budget.json`. A failed workload remains unpaired; no replacement
backend or earlier result is used. The focused real-process check is
`python3 -B tests/benchmarks/cleverwasm/test_budget.py`; schedule it in the shared
benchmark lock slot, like other tests. The driver freezes the
harness, SDK, baseline and tool hashes and verifies them after capture. The
canonical compiler build and input-copy window must be unchanged. After that
window, every workload consumes the captured compiler, runner, SDK and harness;
the final comparison also uses the captured harness and baseline. Work in the
canonical checkout may continue. The receipt records any later canonical source
changes separately, without treating those edits as changes to the measured
inputs. Changed, missing or additional files in the captured SDK or harness
invalidate the capture.

`submitted.json` identifies the attempt. Inspect its saved job and receipts before
retrying. A completed capture writes `fixed.json`, `expanded.json` and a verified
`receipt.json`; full mode also records the exact `full.json` hash in that receipt.
Reports name their scope (`fixed65`, `expanded76` or `full162`) and list the
attempted indices. The validator checks those indices against the original
cohorts. A full report must contain a fresh attempt for all 162 rows, including
the two historically interrupted inputs. A new successful row requires a
current measurement timestamp, source/image/native/profile hashes, positive
compiled-body counts with zero interpreter entries, all build phases, and the
complete warmup/process/sample records. A fresh failure stays unpaired; an
unattempted historical interruption stays unknown. Neither can supply a score.
Failed or interrupted captures retain their evidence and must not
replace the published score. Unpaired rows do not contribute to aggregate
ratios. Unattempted rows have empty arrays; failed or
incomplete pairs retain only their actual samples. The [report index](../suites/run-status.json)
pins the exact files used by the website.

```sh
python3 -B tests/benchmarks/cleverwasm/compare.py \
  --page
python3 -B tests/benchmarks/cleverwasm/compare.py \
  --page "$new_full_capture/full.json"
python3 -B tests/benchmarks/cleverwasm/compare.py \
  --zx01 "$new_full_capture/full.json"
```

`--page` verifies the exact 17 December ZX04 archive, including all 162
attempts and its 152 complete pairs. With a fresh `full.json`, it also checks
the full ZX01 capture against the fixed 65, then compares all workloads paired
in both runs. Ratios below one mean less time in the newer run. The output
identifies lost and gained workloads and records which adapters changed.
`--zx01` keeps its original requirement for a ZX01 measurement.

The comparison reports the full current scope separately from the original
fixed-65 cohort. Before/after timing ratios use only complete matched input
intersections; newly successful inputs are listed as gains, without assigning
historical times to them. These commands verify report structure and evidence
fields; retained artifact files and capture receipts supply the underlying
measurement provenance. Do not publish a full-scope result before its capture
and source/cohort gates complete.

## Check the website report

Run `node tests/benchmarks/cleverwasm/test_site.mjs` from the repository root with the pinned npm dependencies and Chromium installed. Set `CHROMIUM` to override `/usr/bin/chromium`. This offline check recomputes the median and p95 ratios from the saved samples, compares all groups with the rendered page and checks that partial or interpreted runs cannot produce a score. It does not time any workloads.

An optional report path checks a retained capture without changing site assets:
`node tests/benchmarks/cleverwasm/test_site.mjs "$new_full_capture/full.json"`.
The negative unavailable-row fixture also works when a full report has no
unavailable rows; zero-count status labels need not appear in its chart.

## Static indirect calls

The [cleverWASM compiler](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/vm_compile.clvr#L496-L504) gives structurally identical function types a shared identifier. Its [executor](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/vm_exec.clvr#L363-L378) checks the table index, target and signature before calling. The [adapter](indirect.py) uses wasm2c's structural type keys and cross-checks the numeric parameter and result types against the C prototypes. It applies active element segments in order, including overlapping writes and explicit nulls.

For each requested signature, the adapter emits a C99 switch on the guest's runtime index. Only initialized slots of the matching type can call a guest function. Out-of-range, null and incompatible slots abort the process. This covers a single locally defined `funcref` table with constant offsets and local scalar targets. Imported tables, table mutation and multiple results are outside this path. A module can contain indirect calls without taking any of them on the benchmark input.

Run the focused checks with the pinned WABT tools on `PATH`. They translate small Wasm modules, build ZX01 images, check return values and traps, and verify rejection of unsupported table changes and invalid segment bounds.

```sh
make -s -j1 build/ziran-compile build/ziran-run
PATH="$work/tooling/node_modules/.bin:$PATH" python3 -B tests/benchmarks/cleverwasm/test_indirect.py
```

## Profiling byte access

Use `core/sieve` (index 1 in the pinned generator) to separate allocation costs from byte access costs. Inspect the [C99 lowering](../../../src/compiler/frontends/c99/lower.c) for unboxed dereferences and collect heap and execution counters in a separate process outside the timed runs.

```sh
ZIRAN_HEAP_PROFILE="$work/sieve-heap.json" \
ZIRAN_EXECUTION_PROFILE="$work/sieve-entries.tsv" \
  "$work/ziran-run" --config "$work/zx/1/app/launch.json"
```

The [cleverWASM optimizer](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/jit_x86_64_opt.clvr#L759) examines loop limits and memory offsets so it can move proven bounds checks outside a loop. For ZX, measure the cost of each byte load and store and check whether the compiler can keep the index and memory base in registers. Any such optimization must preserve bounds errors and account for memory growth. The timings alone cannot assign a share of the gap to each operation.
