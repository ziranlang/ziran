# Three more PolyBench results on ZX01

These three programs returned incorrect integers in the [Linux comparison](cleverwasm.md)
and were outside the [21-workload follow-up](wasm-core.md). All three now return
the expected values. The original run has no valid ZX01 times for these rows,
so this measurement establishes a baseline for each of them. It leaves the
162-workload report unchanged.

| Workload | ZX01 AOT ms | cleverWASM JIT ms | ZX01 time / cleverWASM time | Compiled bodies |
| --- | ---: | ---: | ---: | ---: |
| `polybench/cholesky` | 28.35862 | 0.039515 | 717.67× | 23 |
| `polybench/fdtd-2d` | 19.53378 | 0.034710 | 562.77× | 22 |
| `polybench/ludcmp` | 27.30426 | 0.035945 | 759.61× | 23 |

On 16 December 2026, each engine ran on CPU 31 of the same Ryzen 9 9950X.
The engines alternated which ran first across four pairs. Each process made
three warm-up calls and five timed calls. The table uses the median of all
20 timed calls per engine. The geometric mean of the three time ratios was
674.45× in cleverWASM’s favor.

The ZX01 entry counters cover guest and adapter code in the image and exclude
the native host. They recorded zero interpreted entries. Separate CPU profiles
placed 35 of 156 samples in the compiled program and the rest in the runtime
executable or libc. The profiles include startup and missed many sampling
intervals. They cannot reliably rank individual functions. A controlled
comparison of memory access costs is the next step.

[Samples, binary hashes, entry counts and CPU profiles](wasm-polybench.json)
