# ZX04 against cleverWASM on the same 65 workloads

On 16 December 2026, ZX04 took **277.79× as long as cleverWASM** on the
geometric mean of the 65 warm median time ratios. The [earlier ZX04 run](cleverwasm.md)
measured 509.43× on these inputs. The ratio fell 45.5%. cleverWASM still won
all 65 comparisons. Parity would be 1×.

| Same inputs | Earlier ratio | New ratio |
| --- | ---: | ---: |
| All 65, median | 509.43× | 277.79× |
| All 65, p95 | 525.24× | 272.38× |
| Ten core workloads, median | 254.56× | 90.23× |

ZX04 medians fell on 60 of 65 inputs. The geometric mean of new time divided
by earlier time was 0.5466 for ZX04 and 1.0024 for the unchanged cleverWASM
binary. The two runs used different compiler, runtime and adapter revisions.
The timing change includes all three and variation between runs.

## Regressions

Four ratios increased. One more ZX04 median increased, on
`compute/as-bignum-u128-div` (+9.6%). Its reference median increased 10.8%.
The largest ratio improvement came from `polybench/deriche`, where the
ZX04 median fell from 599.44 ms to 18.80 ms.

| Workload | Earlier ZX04 median | New ZX04 median | Change in ZX04 / cleverWASM ratio |
| --- | ---: | ---: | ---: |
| `crypto/xxhash-xxh64` | 470.83 ms | 531.17 ms | +12.2% |
| `polybench/floyd-warshall` | 72.87 ms | 75.29 ms | +3.1% |
| `compute/as-bignum-u256` | 192.65 ms | 193.72 ms | +2.7% |
| `polybench/trisolv` | 6.19 ms | 6.36 ms | +1.7% |

## Coverage and checks

The [raw measurements](../../../site/assets/cleverwasm-benchmarks-linux.json)
retain all 162 identities in the [original order](cleverwasm.json). The 65
previously paired inputs were selected before timing. All 65 passed again.
Another 95 inputs were outside this run. The earlier packaging attempts for
`graphics/earcut-triangulate` and `graphics/lodepng-decode` remain unresolved.
Those 97 rows contain no new timings. Their earlier errors remain visible.
The [correctness checks](cleverwasm-correctness.md) and earlier measurements
of [21 workloads](wasm-core.md) and [three PolyBench inputs](wasm-polybench.md)
are separate experiments.

Each engine ran four fresh processes per workload on Linux CPU 31, alternating
which ran first. Every process had 15 seconds to finish three warmup calls and
five timed calls. All eight results had to match the expected i32. The 2,600
samples measure warm export calls only. Compilation, startup and profiling
are excluded. Each workload contributes one ratio of medians or one ratio of
nearest-rank p95 times from 20 samples per engine.

The cleverWASM host verified native compilation of every defined Wasm function.
The ZX04 runner loaded the AOT library for each package. Separate profiles
counted 47,014,808 compiled entries and zero interpreted entries. The sum of
per-image counts of distinct entered functions was 1,517, including the C99
adapter and guest bodies. These counts exclude the native runner. ZX04 uses
WABT 1.0.39 to translate the pinned Wasm before compiling the C99 code.

The compiler and runner were built at `376de6d0d` and frozen at
[the source snapshot](https://git.waozi.xyz/ziran/ziran/src/commit/e5baa7da39f19636b1dd7dff1d2b6b4f3514ce26).
The compiler, runtime, host pin, Makefile and harness were unchanged between
these revisions. The checkout contained unrelated ongoing changes. The file
records the compiler, runner, host, adapter, source, image, AOT library and
execution profile digests. The [validation command](../../../tests/benchmarks/cleverwasm/README.md#check-the-65-workload-comparison)
recomputes the comparison against the earlier report.
