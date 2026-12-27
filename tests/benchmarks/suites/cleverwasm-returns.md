# ZX01 and cleverWASM after the C99 helper and scratch clearing changes

The geometric mean of the 65 warm median ratios was **211.93×** on
2026-12-16 UTC. ZX01 took longer on every input. The ratio
fell 11.0% from the [preceding run](cleverwasm-wide.md). Parity is 1×.

| ZX01 time divided by cleverWASM time | [Original](cleverwasm.md) | [Previous](cleverwasm-wide.md) | Latest |
| --- | ---: | ---: | ---: |
| All 65, median | 509.43× | 238.06× | 211.93× |
| All 65, p95 | 525.24× | 216.14× | 205.20× |
| Ten core inputs, median | 254.56× | 91.00× | 79.18× |

ZX01 medians fell on 60 inputs and rose on 5. Across inputs, the geometric
mean change was −12.5% for ZX01 and −1.7% for the unchanged cleverWASM
binary. The gap narrowed on 53 inputs and widened on 12. The largest gap
was 832.74× on `crypto/xxhash-xxh64`.

## Regressions and targeted inputs

The first four rows revisit the [helper experiment](wide-returns.md). The
remaining rows show the largest increases in the ratio among the other
workloads. Times are warm ZX01 medians in milliseconds.

| Workload | Previous ms | Latest ms | Previous ratio | Latest ratio | Ratio change |
| --- | ---: | ---: | ---: | ---: | ---: |
| `compute/as-bignum-u128-div` | 523.215 | 478.951 | 259.57× | 250.21× | −3.6% |
| `compute/as-bignum-u256` | 70.970 | 64.775 | 307.73× | 287.29× | −6.6% |
| `crypto/xxhash-xxh64` | 127.346 | 112.407 | 931.33× | 832.74× | −10.6% |
| `serialization/zig-base64-codec` | 421.560 | 325.874 | 614.87× | 482.84× | −21.5% |
| `polybench/deriche` | 15.849 | 14.720 | 204.19× | 247.16× | +21.0% |
| `polybench/gramschmidt` | 6.309 | 6.393 | 297.03× | 310.91× | +4.7% |
| `polybench/syr2k` | 4.567 | 4.704 | 257.07× | 267.59× | +4.1% |

The largest ZX01 median increase was +3.0% on `polybench/syr2k`.
Within the ten core workloads, ZX01 median changes ranged from
−39.7% on `core/crc32` to +0.7% on `core/quicksort`.
Both engines were measured again. These changes include variation between
runs as well as changes to the compiler and runtime.

## First call, warm calls and fresh processes

Each row below uses the geometric mean of 65 ratios. Within each workload
we took the median for each engine before dividing. The first call is the
first export after loading and instantiation in a new process. No operating
system cache was flushed.

| Interval | Observations per engine per input | ZX01 / cleverWASM | ZX01 faster | cleverWASM faster |
| --- | ---: | ---: | ---: | ---: |
| First export | 4 | 208.81× | 0 | 65 |
| Warm export | 20 | 211.93× | 0 | 65 |
| Launch through exit, eight calls | 4 | 47.23× | 0 | 65 |

Whole-process wall time includes loading, instantiation, printing, exit and
parent subprocess overhead. It includes cleverWASM's JIT compilation. ZX01
packages were compiled in advance. The pinned cleverWASM host does not
separate its compilation time. Only warm calls contribute to the main score.

| ZX01 preparation stage | Median per input | Sum over 65 inputs |
| --- | ---: | ---: |
| wasm2c and C99 adaptation | 67.81 ms | 4.42 s |
| C99 to ZX01 | 14.56 ms | 1.61 s |
| Native AOT package | 1,388.46 ms | 201.36 s |

Two package workers ran before timing. Their stage durations can overlap.
The sums describe cumulative work across packages.

## Inputs and verification

The [raw data](https://git.waozi.xyz/ziran/ziran/src/commit/8d7b0e145efda1da0a73fc9059e61684c6878572/site/assets/cleverwasm-benchmarks-linux.json) preserve
all 162 identities in [manifest order](cleverwasm.json). All 65 measured
inputs used the same Wasm and generated C99 bytes as the [previous run](cleverwasm-wide.json).
Another 95 inputs remained outside the timing set. The interrupted builds
for `graphics/earcut-triangulate` and `graphics/lodepng-decode` remain
unknown. All 97 unpaired rows retain their earlier errors and empty samples.

Each engine ran four fresh processes per input on Linux CPU 31. The first
engine alternated between pairs. Each process had 15 seconds for three
warmups and five measured calls. All 1,560 warmups and 2,600 measured calls
returned the expected i32. The p95 uses the nineteenth of 20 sorted warm
times. No profiling ran inside a measurement process.

The cleverWASM host checked native compilation of every defined Wasm
function. Separate ZX01 profiles counted 39,810,328 compiled entries and
zero interpreted entries. Distinct entered bodies summed to 1,512 across
images, including guest functions and the C99 adapter and excluding the host.

The [source revision](https://git.waozi.xyz/ziran/ziran/commit/1495e25669ddc76b6d6fc29bfc874e6d106c571e) included
the [C99 helper change](https://git.waozi.xyz/ziran/ziran/commit/1495e25669ddc76b6d6fc29bfc874e6d106c571e) and
[bounded scratch clearing](https://git.waozi.xyz/ziran/ziran/commit/354e3847514d61d1501731704527b7ed8c7f7724).
The 578 scanned inputs stayed stable through the build and capture at
2026-12-16T21:23:41+00:00. The raw report records 3 source differences from
that revision. They are the three Python files in the
[measurement harness update](https://git.waozi.xyz/ziran/ziran/commit/a260ba47852344234fb84cce157745a6fe573262). See the
[reproduction and validation steps](../cleverwasm/README.md).

## Related experiments

These follow-ups used their own inputs or controls. Their samples do not
contribute to the 65 ratios above.

| Experiment | What it measures |
| --- | --- |
| [Memory checks](wasm-memory.md) and [16 memory workloads](wasm-views.md) | Memory representation and floating-point correctness, then paired timings |
| [21 core and recovered inputs](wasm-core.md) | Ten core workloads and eleven earlier misses |
| [Three PolyBench programs](wasm-polybench.md) | First correct pairs on three further inputs |
| [Ten integer inputs](wasm-integer.md) and [six floating-point inputs](wasm-float-calls.md) | Two adapter implementations on the same inputs within each experiment |
| [Three word loops](word-loops.md) | Unsigned conversions across loop iterations |
| [Three allocation-heavy inputs](wide-locals.md) | Keeping 64-bit locals in registers |
| [Four helper programs](wide-returns.md) | Returning a wide result without boxing it, with three unchanged controls |
| [Four argument tests](wide-arguments.md) | Passing 64-bit arguments to private functions in a later compiler, with two unchanged controls |
| [Base64](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/scratch-clearing.md) | Bounding scratch clearing in the shared decoder |

The [21 checksum recoveries](https://git.waozi.xyz/ziran/ziran/src/commit/ede7efedb36b20904ecf0f127720ba34ac0c0842/plans/zx04/suites/cleverwasm-unpaired.md) used separate validation runs.
Their timings were discarded. These are distinct from the 21-workload
core and memory timing experiment.

The [expanded comparison](cleverwasm-expanded.md) adds eleven verified
pairs and leaves all 65 measurements above unchanged.
