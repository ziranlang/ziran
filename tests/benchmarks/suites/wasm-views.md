# ZX01 and cleverWASM on 16 memory workloads

On 16 December 2026, all 16 selected workloads returned the expected result.
**cleverWASM won all 16.** The geometric mean of the ZX01 to cleverWASM
median time ratios was 338.09×. This subset includes five core workloads,
ten previously incorrect results and one timeout from the [full run](cleverwasm.md).
It cannot estimate the performance of the entire 162-workload suite.

Across the 15 workloads that finished both focused runs, the gap shrank
from 641.12× to 312.03×. ZX01 itself ran 2.05× faster by geometric mean.
Twelve medians fell. Sieve, JSON scanning and Base64 took longer. Sparse CG
exceeded the earlier process budget and contributes only to the new 16-case
result. The five core workloads were timed in all three runs. Their gap
was 364.30× in the full run, 140.10× in the first focused run and 127.35×
in the second.

| Workload | Previous ZX01 ms | New ZX01 ms | New cleverWASM ms | New time ratio | Compiled bodies |
| --- | ---: | ---: | ---: | ---: | ---: |
| `core/memscan` | 1.6945 | 1.1221 | 0.005240 | 214.1× | 14 |
| `core/sieve` | 7.5069 | 8.3188 | 0.043030 | 193.3× | 14 |
| `core/sha256` | 2.1459 | 2.1072 | 0.010800 | 195.1× | 16 |
| `core/quicksort` | 8.1119 | 6.4005 | 0.139946 | 45.7× | 15 |
| `core/json_scan` | 0.3398 | 0.3786 | 0.004175 | 90.7× | 18 |
| `graphics/as-raytracer-bvh` | 126.0520 | 48.2538 | 0.067445 | 715.4× | 12 |
| `graphics/stb-perlin-terrain` | 410.6148 | 134.7886 | 0.206336 | 653.2× | 11 |
| `polybench/correlation` | 68.2679 | 9.2122 | 0.013760 | 669.5× | 22 |
| `polybench/adi` | 148.1936 | 16.4814 | 0.052825 | 312.0× | 22 |
| `polybench/durbin` | 51.9980 | 10.7698 | 0.008910 | 1208.7× | 23 |
| `polybench/lu` | 411.6488 | 41.8489 | 0.049306 | 848.8× | 23 |
| `compute/zig-sparse-cg` | Timeout | 481.9913 | 0.427987 | 1126.2× | 14 |
| `compression/lz4-compress-text` | 76.7767 | 70.9463 | 0.153056 | 463.5× | 27 |
| `compression/lz4-decompress-text` | 264.9207 | 252.3136 | 1.074415 | 234.8× | 27 |
| `compression/zig-huffman-codec` | 586.4517 | 514.6541 | 2.244185 | 229.3× | 26 |
| `serialization/tinygo-base64-codec` | 73.7243 | 80.3104 | 0.259952 | 308.9× | 22 |

## What changed

The [first run](wasm-words.json) used the [corrected word adapter](wasm-memory.md).
The [second run](wasm-views.json) uses a little-endian DataView over a single
byte buffer for modules with floating-point memory operations. Integer reads
observe the same bits that float writes store. Integer-only modules access
aligned words directly and split unaligned accesses. In separate checks,
both layouts preserved data through memory growth and a store crossing a
page boundary. The adapter assumes trusted fixtures and does not implement
general Wasm traps or NaN payload preservation.

Both runs used the same runner and cleverWASM host. The compiler hashes
also changed, so the timing difference includes more than the adapter.
A [separate experiment](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/llvm.md#native-binary32-rounding) isolates LLVM
rounding on identical ZX01 images.

## Measurement

The [harness](../cleverwasm/README.md) alternated
process order across four pairs on Linux CPU 31. Each fresh process had
15 seconds for startup, three warmups and five measured calls. Times are
medians of 20 measured calls per engine. Each input kept its original Wasm
hash, arguments, export and expected i32. ZX01 ran translated C99 through
AOT. cleverWASM ran the original Wasm through its JIT. The last column counts
distinct compiled image functions entered during validation, including C99
helpers and excluding the host. No interpreted entries were recorded for
any timed workload.
