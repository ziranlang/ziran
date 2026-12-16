# ZX04 and cleverWASM after the C99 compiler changes

On 16 December 2026, ZX04 took **238.06× as long as cleverWASM** on the
same 65 inputs. The geometric mean of the warm median time ratios
fell 14.3% from the [preceding run](cleverwasm-recheck.md). cleverWASM
won every comparison. Parity would be 1×.

| Fixed workloads | [Original](cleverwasm.md) | [Previous](cleverwasm-recheck.md) | Latest |
| --- | ---: | ---: | ---: |
| All 65, median | 509.43× | 277.79× | 238.06× |
| All 65, p95 | 525.24× | 272.38× | 216.14× |
| Ten core inputs, median | 254.56× | 90.23× | 91.00× |

ZX04 medians fell on 39 inputs and rose on 26. The geometric mean of
latest time divided by previous time was 0.8639 for ZX04 and 1.0081 for the
unchanged cleverWASM binary. The gap narrowed on 46 inputs and widened
on 19. The largest remaining ratio was 931.33× on
`crypto/xxhash-xxh64`.

## Where the ratios changed

The first three rows revisit the [64-bit integer experiment](wide-locals.md)
with fresh measurements of both engines. The next three show the largest
increases in the ratio. Each time in the table is a ZX04 median in milliseconds.

| Input | Previous ms | Latest ms | Previous ratio | Latest ratio | Ratio change |
| --- | ---: | ---: | ---: | ---: | ---: |
| `crypto/xxhash-xxh64` | 531.17 | 127.35 | 3,876.11× | 931.33× | -76.0% |
| `compute/as-bignum-u256` | 193.72 | 70.97 | 844.21× | 307.73× | -63.5% |
| `compute/as-bignum-u128-div` | 1,164.65 | 523.22 | 557.05× | 259.57× | -53.4% |
| `polybench/floyd-warshall` | 75.29 | 85.98 | 519.34× | 588.67× | +13.3% |
| `core/fib` | 54.65 | 54.59 | 75.85× | 83.29× | +9.8% |
| `compute/moonbit-nbody-sim` | 502.56 | 547.46 | 184.95× | 200.71× | +8.5% |

On the ten core inputs the ratio rose 0.8%, from 90.23× to 91.00×.
For `core/fib`, the ZX04 median changed by only 0.05 ms. The cleverWASM
median fell from 0.720 to 0.656 ms, increasing the ratio. On
`polybench/floyd-warshall`, ZX04 itself took 14.2% longer.

The earlier 67.3% reduction compared two ZX04 compilers on three selected
workloads. This run measures the entire fixed set against cleverWASM. It
includes changes to the compiler and runner and variation between runs.

## What was measured

The [raw data](../../../site/assets/cleverwasm-benchmarks-linux.json) keep all
162 rows in [manifest order](cleverwasm.json). The 65 packages used the same
Wasm and generated C99 bytes as the [previous run](cleverwasm-recheck.json).
Another 95 inputs were outside this measurement. The interrupted builds for
`graphics/earcut-triangulate` and `graphics/lodepng-decode` remain unknown.
All 97 unpaired rows preserve their earlier errors and have no new samples.

Each engine ran four fresh processes per input on Linux CPU 31. The first
engine alternated between pairs. Each process had 15 seconds for three
warmups and five timed calls. Every call returned the expected i32. The
2,600 timed samples cover warm exports only. Each ratio uses the median or
nearest-rank p95 of 20 samples per engine. Each workload has equal weight.

The cleverWASM host checked native compilation of every defined Wasm function.
Separate ZX04 profiles counted 47,014,808 compiled entries and zero interpreted
entries. The sum of distinct entered bodies per image was 1,517, including
the guest and C99 adapter and excluding the native runner. Compilation,
startup and profiling were outside the timed intervals.

## Source and verification

The frozen build at 19:28:27 UTC included the [register and allocation
changes](https://git.waozi.xyz/ziran/ziran/commit/d092a95a4b27f5d153948b094f3c42aeaab42a1c)
and the subsequent [C99 array changes](https://git.waozi.xyz/ziran/ziran/commit/66675b89fba56b17876ec2c83ce86d9cf1e556ae).
The checkout also contained edits in two Python frontend files and ten HTML
files. The 575 scanned source hashes stayed stable through build and capture.
The data record the changed hashes, compiler, runner, SDK, harness and
per-package image, native library and profile digests. The [validation
commands](../../../tests/benchmarks/cleverwasm/README.md#check-the-65-workload-comparison)
check both runs against the same original ZX04 report.
