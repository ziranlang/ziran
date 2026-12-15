# ZX03 AOT and cleverWASM JIT

The [Linux comparison](https://ziran-lang.org/benchmarks?compare=cleverwasm&platform=linux) reads the [complete report](../../../site/assets/cleverwasm-benchmarks-linux.json). Choose a workload group to see individual timings, expected values and unpaired results. The commands below replace the website report at the end of the run. Keep the intermediate `progress.json` out of the website.

Run from the Ziran root on x86-64 Linux with the Ziran build dependencies, Python 3.11+, npm, curl, clang-19, Bash, GNU coreutils and util-linux. Use an empty scratch directory on an executable volume. Building the verified Clever compiler output and packaging the larger guests can take several minutes. `JOBS` controls parallel builds and untimed validation. Timed runs are always serial.

```sh
work="${XDG_CACHE_HOME:-$HOME/.cache}/ziran/cleverwasm/$(date -u +%Y%m%dT%H%M%SZ)"
mkdir -p "$work"
sh tests/benchmarks/cleverwasm/prepare.sh "$work"
python3 -B tests/benchmarks/cleverwasm/run.py "$work" --output site/assets/cleverwasm-benchmarks-linux.json
```

`prepare.sh` verifies the downloaded archives. The [ten core fixtures](https://github.com/cleverlang/clever-wasm/tree/cbfb4f91e87743de56dfb0b502912af7e0beee0c/bench_latest) come from the upstream workload generator. [wasm.fyi](https://github.com/wasm-fyi/wasm.fyi/tree/3756a7903f2264a7c1895a33ae2d6ef412fa23b8/corpora) supplies 152 more fixtures with hashes, arguments and expected results.

The cleverWASM host executes the original Wasm and verifies native compilation for every defined function. The Ziran compiler takes C99, so the benchmark first runs WABT wasm2c on the same bytes. The adapter preserves the guest functions and replaces WABT's host glue with a single instance, linear storage and a timed export call. Use only these trusted inputs. ZX03 has no direct Wasm loader here. This adapter does not implement general Wasm validation, trap semantics, NaN payloads, arbitrary unaligned accesses or equivalent host boundaries. Passing a checksum demonstrates agreement for that input only.

Each package gets a separate execution profile. A translated case needs compiled entries and zero interpreted entries. Each measured pair starts fresh processes on the same logical CPU, reversing order across four pairs. Each process times three warmups and five samples with a monotonic clock. The ZX clock uses its Linux syscall interface. The cleverWASM host calls `clock_gettime` directly. The timed intervals include call and timing overhead. They exclude translation, compilation, process startup, module instantiation, output and validation. Every warmup and every measured call must match the expected i32. A process has a 15-second budget including startup and warmups.

The report retains every workload. Missing builds, unsupported operations, timeouts, non-native execution and wrong results remain unpaired. No time is imputed. Compare the median of each side's 20 measured calls and aggregate only complete pairs. A ratio above one for ZX03 time divided by cleverWASM time means cleverWASM was faster. These results describe this translation path on this machine. They do not rank the engines on other applications.

## Check the website report

Run `node tests/benchmarks/cleverwasm/test_site.mjs` from the repository root with the pinned npm dependencies and Chromium installed. Set `CHROMIUM` to override `/usr/bin/chromium`. This offline check recomputes the median and p95 ratios from the saved samples, compares all groups with the rendered page and checks that partial or interpreted runs cannot produce a score. It does not time any workloads.

## Static indirect calls

The [cleverWASM compiler](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/vm_compile.clvr#L496-L504) gives structurally identical function types a shared identifier. Its [executor](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/vm_exec.clvr#L363-L378) checks the table index, target and signature before calling. The [adapter](indirect.py) uses wasm2c's structural type keys and cross-checks the numeric parameter and result types against the C prototypes. It applies active element segments in order, including overlapping writes and explicit nulls.

For each requested signature, the adapter emits a C99 switch on the guest's runtime index. Only initialized slots of the matching type can call a guest function. Out-of-range, null and incompatible slots abort the process. This covers a single locally defined `funcref` table with constant offsets and local scalar targets. Imported tables, table mutation and multiple results are outside this path. A module can contain indirect calls without taking any of them on the benchmark input.

Run the focused checks with the pinned WABT tools on `PATH`. They translate small Wasm modules, build ZX03 images, check return values and traps, and verify rejection of unsupported table changes and invalid segment bounds.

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
