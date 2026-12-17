# ZX01 AOT and cleverWASM JIT on Linux, 16 December 2026

**cleverWASM won all 65 complete comparisons.** The [Linux measurements](cleverwasm.json)
cover all 162 workloads. The ZX01 run kept every match from the original 60,
added five matches and left 97 workloads unpaired. Across the 65 matches,
ZX01 took 509.43× as long as cleverWASM on the geometric mean of median warm
call times. The corresponding p95 ratio was 525.24×.

| Workloads | Matched | Unpaired | ZX wins | cleverWASM wins | ZX time / cleverWASM time |
| --- | ---: | ---: | ---: | ---: | ---: |
| ZX03, original corpus | 60 | 102 | 0 | 60 | 551.59× |
| ZX01, original 60 only | 60 | 0 | 0 | 60 | 474.06× |
| ZX01, entire corpus | 65 | 97 | 0 | 65 | 509.43× |

The [fixed comparison](cleverwasm-comparison.json) shows a 14.1% decrease in
the time ratio on the same 60 inputs. Both runtimes recorded lower medians
on all 60. The geometric mean of the new time divided by the original time
was 0.4583 for ZX and 0.5333 for the unchanged cleverWASM binary. This large
change in the reference timings prevents attributing the raw improvement to
the compiler alone. The ZX-to-cleverWASM ratio increased on 11 workloads,
most on `core/json_scan` (+40.7%), `text/zig-uri-parse` (+27.5%) and
`polybench/doitgen` (+16.7%).

## ZX build and validation outcomes

| Outcome before timing | ZX03 | ZX01 |
| --- | ---: | ---: |
| Ready for timing | 60 | 65 |
| Wrong i32 result | 56 | 53 |
| Aborted during validation | 16 | 17 |
| Exceeded 15 seconds per process | 16 | 15 |
| Exceeded 300 seconds to package | 11 | 7 |
| Interrupted during packaging | 0 | 2 |
| Requires an equivalent external call | 2 | 2 |
| Failed in wasm2c | 1 | 1 |
| **All workloads** | **162** | **162** |

Five more workloads passed ZX01 validation. `compute/as-bignum-u128-div`,
`compute/moonbit-nbody-sim` and `serialization/zig-base64-codec` previously
exceeded the execution limit. `crypto/tinygo-sha256-hmac` previously exceeded
the packaging limit. Only `polybench/deriche` moved from an incorrect result
to a correct one. The count of wrong results also changes when workloads
abort, time out or fail to build before returning a value.

The adapter cannot compare `calls/host-to-wasm` and `calls/wasm-to-host`
with equivalent host boundaries. WABT itself reported an out-of-bounds
memory access translating `text/wasmparser-module-walk`. The [raw results](cleverwasm.json)
retain each unpaired workload with its specific errors, including expected
and observed values for mismatches. No missing time contributes to the score.

On `serialization/tinygo-json-twitter-parse`, cleverWASM also failed its
native compilation check in all four processes. ZX01 returned a wrong result
on that input, so the workload counts only once among the 97 unpaired cases.

The 65 successful ZX01 profiles recorded 24,969,628 compiled entries and
zero interpreted entries. They entered 1,632 distinct image function bodies
summed across the 65 packages. These counts include the C99 adapter and guest
functions. They exclude the native runner. No separate ZX module libraries
were loaded. Profiling ran outside the timed processes.

## What ran

The [harness](../../../tests/benchmarks/cleverwasm/README.md) ran on logical
CPU 31 of an AMD Ryzen 9 9950X. For each workload, cleverWASM used the original
Wasm in its x86-64 JIT. ZX01 ran a C99 translation produced with WABT 1.0.39
and packaged ahead of time. Each pair started fresh processes in alternating
order. The timing covers only warm export calls. It excludes translation,
compilation, process startup and initialization. Each of four processes per
side had 15 seconds to finish three warmups and five timed calls. Every call
had to return the expected i32. The score uses the ratio of the two medians
of 20 calls for each complete workload, then the geometric mean across workloads.

The [comparison](../../../tests/benchmarks/cleverwasm/compare.py) checks every
ID, Wasm SHA-256 digest, export, argument list and expected value against the
[15 December ZX03 report](https://git.waozi.xyz/ziran/ziran/raw/commit/09ebbe9a75a19d18b8a6eb901bd889a11ab7d06d/site/assets/cleverwasm-benchmarks-linux.json).
The hardware description, OS, affinity, sampling design, corpus revisions and
cleverWASM host binary also match. The runs took place on different days.
The change in cleverWASM time on the same inputs helps quantify variation
between runs.

The ZX01 build used `38a5617f1da2` with local changes. The [raw report](cleverwasm.json)
records the full compiler and runner hashes (`fefbc993e628` and `10039d9e04a5`),
plus the image and native library hashes for every completed package. The run
used that same frozen runner for every ZX01 invocation. This compiler predates
the later changes tested in the [typed comparison](typed.md).

An interruption left 73 completed build records and two incomplete packages.
The continuation preserved those records and processed the remaining 87 inputs
once with the same tools. The recovered native helper object matched all eight
surviving objects byte for byte (SHA-256
`2443804b2a5b7bf01781685fc35100f46fc759b5511d7094b9862b07c4704d42`).
`graphics/earcut-triangulate` and `graphics/lodepng-decode` had no final
package or recorded outcome. Both remain unpaired. Neither belonged to the
original 60.

All 159 generated C sources reproduced byte for byte from their saved WABT
output with the [adapter at 28cd7ea93](https://git.waozi.xyz/ziran/ziran/src/commit/28cd7ea93f809fa50e9da048a79a7124a90a41b8/tests/benchmarks/cleverwasm).
This pins the adapter, its indirect-call lowering and both C headers used
for this batch. Changes to memory translation after that revision require
separate measurements.
