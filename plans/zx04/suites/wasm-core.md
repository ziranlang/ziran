# ZX04 and cleverWASM on 21 Linux workloads

On 16 December 2026, **cleverWASM won all 21 comparisons**. Every ZX04
export returned the expected i32. The geometric mean of ZX04 median time
divided by cleverWASM median time was 206.78×. A ratio of 1× means a tie.

- Across all ten core workloads, ZX04 ran 2.83× faster than in the
  [162-workload run](cleverwasm.md). Its time fell on every core workload.
  The same cleverWASM executable ran 1.02× faster. The gap on those ten
  workloads fell from 254.56× to 92.25×.
- Across the [previous 16 workloads](wasm-views.md), the ratio fell from
  338.09× to 286.80×. Twelve ZX04 medians fell. Four rose, including Huffman
  (+24.53%), LZ4 compression (+2.89%), memscan (+2.72%) and LZ4 decompression
  (+0.24%). Small differences may reflect timing variation. A later
  [adapter comparison](wasm-integer.md) isolates the Huffman slowdown to
  the package and measures the revised integer accesses.
- The eleven non-core cases had ten incorrect results and one timeout in
  the full run. That run still has 65 valid pairs and 97 unpaired workloads.
  The new selection cannot establish a speed ratio for the whole suite.

## Warm export times

The earlier ratio uses the full run for the ten core rows and the previous
16-workload run for the other eleven. Each new ratio uses the unrounded
medians from the [raw samples and build hashes](wasm-core.json).

| Workload | Earlier ratio | New ZX04 ms | New cleverWASM ms | New time ratio | Compiled bodies |
| --- | ---: | ---: | ---: | ---: | ---: |
| `core/fib` | 129.3× | 46.8127 | 0.646025 | 72.5× | 8 |
| `core/sieve` | 563.0× | 7.2991 | 0.043320 | 168.5× | 13 |
| `core/sha256` | 582.3× | 1.8563 | 0.010855 | 171.0× | 16 |
| `core/crc32` | 44.6× | 6.2931 | 0.411135 | 15.3× | 13 |
| `core/quicksort` | 100.9× | 5.9763 | 0.139400 | 42.9× | 14 |
| `core/memscan` | 604.3× | 1.1526 | 0.005200 | 221.7× | 13 |
| `core/bsearch` | 134.2× | 4.8797 | 0.090525 | 53.9× | 13 |
| `core/chacha20` | 423.6× | 0.8621 | 0.004965 | 173.6× | 17 |
| `core/matmul_i32` | 543.0× | 1.6890 | 0.008695 | 194.2× | 13 |
| `core/json_scan` | 320.9× | 0.3346 | 0.004140 | 80.8× | 18 |
| `polybench/correlation` | 669.5× | 6.5299 | 0.013780 | 473.9× | 22 |
| `polybench/lu` | 848.8× | 28.7476 | 0.049155 | 584.8× | 23 |
| `graphics/as-raytracer-bvh` | 715.4× | 34.9530 | 0.067515 | 517.7× | 12 |
| `compute/zig-sparse-cg` | 1126.2× | 337.7116 | 0.421714 | 800.8× | 13 |
| `graphics/stb-perlin-terrain` | 653.2× | 97.1772 | 0.206645 | 470.3× | 11 |
| `polybench/adi` | 312.0× | 11.5313 | 0.052500 | 219.6× | 22 |
| `polybench/durbin` | 1208.7× | 7.3497 | 0.008970 | 819.4× | 23 |
| `compression/lz4-compress-text` | 463.5× | 72.9936 | 0.147840 | 493.7× | 27 |
| `compression/lz4-decompress-text` | 234.8× | 252.9253 | 1.066264 | 237.2× | 27 |
| `compression/zig-huffman-codec` | 229.3× | 640.9100 | 2.237779 | 286.4× | 26 |
| `serialization/tinygo-base64-codec` | 308.9× | 75.0257 | 0.258475 | 290.3× | 22 |

The [harness](../../../tests/benchmarks/cleverwasm/README.md) pinned both
engines to logical CPU 31 on a Ryzen 9 9950X. Four pairs alternated process
order. Each fresh process had 15 seconds for startup, three warmups and five
measured calls. The median covers 20 calls per engine, excluding startup and
compilation. The harness checked warmup and measured results. A matching
checksum alone does not establish full Wasm compatibility.

cleverWASM ran the original Wasm through its JIT. ZX04 ran the same workload
through wasm2c, the [C99 adapter](wasm-views.md) and LLVM AOT. A separate
profile counted distinct compiled image functions entered, including C99
helpers and excluding the host. It recorded zero interpreted entries in all
21 cases. Compiled code still calls runtime helpers. These measurements do
not cover cold startup or downloaded Android apps.

## Isolating C99 and runtime costs

The [controlled experiments](wasm-dispatch.json) used four alternating
rounds with fresh processes. Each column pair below holds the other stage
fixed. These development packages used an experimental integer loop pass
on both sides. The 21-case run above excludes that pass.

| Workload | Original C99 ms | Literal index ms | Original runner ms | Numeric dispatch and byte access ms |
| --- | ---: | ---: | ---: | ---: |
| Correlation | 9.0601 | 7.7017 | 7.6270 | 7.2614 |
| LU | 41.5003 | 34.8580 | 34.4958 | 32.3250 |
| Ray tracer | 48.2738 | 39.6865 | 39.5598 | 38.7846 |
| Sparse CG | 456.8343 | 368.5767 | 367.2950 | 346.5721 |

The first experiment used the same C source, AOT compiler and runner.
The frontend now emits the literal name as an image string index without
first allocating an unused C pointer. Correlation kept all 81 method call
sites while static object creation sites in LLVM fell from 175 to 87.

The second experiment used each updated package unchanged with two runners
built by Clang 19. The runtime recognizes numeric methods earlier and accesses
native-order bytes directly after conversion and bounds checks. It still
handles unaligned accesses and reversed byte order.

The final build also resolves the default DataView prototype once at creation.
It keeps a reference to the prototype so later edits, getters and method
replacements remain observable. This change was outside the two controlled
experiments. Differences between runs also include other compiler changes and
host variation, so the separate speedups cannot simply be added together.
