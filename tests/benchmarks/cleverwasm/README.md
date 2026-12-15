# ZX03 AOT and cleverWASM JIT

Run from the Ziran root on x86-64 Linux with the Ziran build dependencies, Python 3.11+, npm, curl, clang-19, Bash, GNU coreutils and util-linux. Use an empty scratch directory on an executable volume. Building the verified Clever compiler output and packaging the larger guests can take several minutes. `JOBS` controls parallel builds and untimed validation. Timed runs are always serial.

```sh
work=$(mktemp -d)
sh tests/benchmarks/cleverwasm/prepare.sh "$work"
python3 -B tests/benchmarks/cleverwasm/run.py "$work" --output /tmp/cleverwasm.json
```

`prepare.sh` verifies the downloaded archives. The [ten core fixtures](https://github.com/cleverlang/clever-wasm/tree/cbfb4f91e87743de56dfb0b502912af7e0beee0c/bench_latest) come from the upstream workload generator. [wasm.fyi](https://github.com/wasm-fyi/wasm.fyi/tree/3756a7903f2264a7c1895a33ae2d6ef412fa23b8/corpora) supplies 152 more fixtures with hashes, arguments and expected results.

The cleverWASM host executes the original Wasm and verifies native compilation for every defined function. The Ziran compiler takes C99, so the benchmark first runs WABT wasm2c on the same bytes. The adapter preserves the guest functions and replaces WABT's host glue with a single instance, linear storage and a timed export call. Use only these trusted inputs. ZX03 has no direct Wasm loader here. This adapter does not implement general Wasm validation, trap semantics, NaN payloads, arbitrary unaligned accesses, indirect tables or equivalent host boundaries. Passing a checksum demonstrates agreement for that input only.

Each package gets a separate execution profile. A translated case needs compiled entries and zero interpreted entries. Each measured pair starts fresh processes on the same logical CPU, reversing order across four pairs. Each process times three warmups and five samples with a monotonic clock. The ZX clock uses its Linux syscall interface. The cleverWASM host calls `clock_gettime` directly. The timed intervals include call and timing overhead. They exclude translation, compilation, process startup, module instantiation, output and validation. Every warmup and every measured call must match the expected i32. A process has a 15-second budget including startup and warmups.

The report retains every workload. Missing builds, unsupported operations, timeouts, non-native execution and wrong results remain unpaired. No time is imputed. Compare the median of each side's 20 measured calls and aggregate only complete pairs. A ratio above one for ZX03 time divided by cleverWASM time means cleverWASM was faster. These results describe this translation path on this machine. They do not rank the engines on other applications.

## Reading the performance gap

The sieve is useful for separating allocation costs from byte access costs. In a separate Linux profile, the earlier ZX build allocated 4,638,820 objects over eight calls. The build with [unboxed C99 dereferences](../../../src/compiler/c99/lower.c) allocated 176. Both builds returned the expected prime count. Across four unprofiled pairs the median fell from 127.19 ms to 51.97 ms. Several compiler changes landed between builds, so these timings measure their combined effect.

To inspect a new build, profile the same single process separately from the timed runs. Index 1 is `core/sieve` in the pinned generator.

```sh
ZIRAN_HEAP_PROFILE="$work/sieve-heap.json" \
ZIRAN_EXECUTION_PROFILE="$work/sieve-entries.tsv" \
  "$work/ziran-run" --config "$work/zx/1/app/launch.json"
```

The remaining gap is large even with very few allocations. The [cleverWASM optimizer](https://github.com/cleverlang/clever-wasm/blob/cbfb4f91e87743de56dfb0b502912af7e0beee0c/src/jit_x86_64_opt.clvr#L759) examines loop limits and memory offsets so it can move proven bounds checks outside a loop. For ZX, measure the cost of each byte load and store and check whether the compiler can keep the index and memory base in registers. Any such optimization must preserve bounds errors and account for memory growth. The timings alone cannot assign a share of the gap to each operation.
