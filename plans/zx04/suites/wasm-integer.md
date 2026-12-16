# Integer memory access in the ZX04 benchmark adapter

On 16 December 2026, the revised C99 adapter reduced Huffman time by 26.7%,
LZ4 compression by 23.0% and decompression by 13.6%. **cleverWASM remained
faster on all ten inputs.** These gains apply to translating Wasm integer
memory operations for the benchmark. They do not predict app performance.

## Where the Huffman regression occurred

Huffman had slowed by 24.53% between the [16-case](wasm-views.md) and
[21-case](wasm-core.md) runs. Both used identical Huffman C sources. A
separate experiment ran both archived packages on each runner in four
balanced rounds. The slowdown followed the package on both runners.
This comparison cannot isolate a single change in the compilers.

| Runner | 16-case package ms | 21-case package ms |
| --- | ---: | ---: |
| 16-case runner | 509.5483 | 645.6443 |
| 21-case runner | 503.1610 | 636.0023 |

A separate profile of the 21-case package counted 18,957,200 `load16` calls
and 1,986,080 `store16` calls over eight Huffman exports. The new adapter
accesses aligned halfwords directly. Odd addresses still use two byte
operations. Unaligned 32-bit operations now combine two adjacent slots and
preserve the surrounding bytes on writes. Huffman entered 1,986,326 compiled
bodies counting repeated calls, down from 22,929,606. All four new Huffman
process medians were lower than all four control medians.

## Controlled adapter comparison

The [measurements](wasm-integer.json) use the same ZX04 compiler, runner,
Wasm inputs and cleverWASM JIT as the 21-case run. The only change to the
translated C source was the adapter header. Each round measured both ZX04
packages and the original Wasm in separate processes on logical CPU 31.
Four rounds varied the order. Each process had a 15-second limit, three
warmups and five measured calls. The table uses median warm call times in
milliseconds. The ratio divides the new ZX04 median by the cleverWASM median.
Change is relative to the control ZX04 package timed in this experiment.

| Workload | Before ms | After ms | cleverWASM ms | Ratio | Change | Compiled bodies |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `compression/zig-huffman-codec` | 659.8806 | 483.5022 | 2.261424 | 213.8× | -26.7% | 24 |
| `compression/lz4-compress-text` | 73.4198 | 56.5574 | 0.148990 | 379.6× | -23.0% | 27 |
| `compression/lz4-decompress-text` | 261.5983 | 225.8908 | 1.076812 | 209.8× | -13.6% | 27 |
| `serialization/tinygo-base64-codec` | 75.8346 | 73.4547 | 0.260195 | 282.3× | -3.1% | 21 |
| `core/memscan` | 1.1593 | 1.1578 | 0.005240 | 220.9× | -0.1% | 13 |
| `core/sha256` | 1.8525 | 1.8963 | 0.010835 | 175.0× | +2.4% | 16 |
| `core/matmul_i32` | 1.6894 | 1.6957 | 0.008780 | 193.1× | +0.4% | 13 |
| `core/chacha20` | 0.8274 | 0.8129 | 0.005030 | 161.6× | -1.7% | 17 |
| `core/quicksort` | 5.9954 | 6.0153 | 0.137301 | 43.8× | +0.3% | 14 |
| `core/bsearch` | 4.9174 | 5.0778 | 0.091485 | 55.5× | +3.3% | 13 |

For the first four workloads, the geometric mean ratio fell from 317.65×
to 263.30×. The six core workloads showed no consistent improvement. Their
ratio rose from 118.79× to 119.66×, with four higher ZX04 medians. Across
all ten the ratio fell from 176.06× to 164.04×. This subset differs from
the ten core workloads in the [earlier comparison](wasm-core.md).

Every warmup and measured call returned the expected i32. Separate execution
profiles counted distinct image functions entered, including C99 helpers
and excluding the host. All recorded zero interpreted entries. Portable and
AOT checks also covered 96 combinations of offsets and values around a page
boundary, adjacent bytes, the end of memory and successful and refused growth.
The [adapter](../../../tests/benchmarks/cleverwasm/README.md) remains limited
to trusted fixtures.
