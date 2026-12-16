# Unsigned values across ZX04 loop iterations

ZX04 AOT took **3.8% less time** by geometric mean on three changed core
workloads. The new compiler won 33 of 36 paired rounds against the control.
cleverWASM remained faster on all three. The geometric mean of the ZX04 to
cleverWASM time ratios fell from **145.94× to 140.33×**.

| Workload | Control ms | New ms | Change | cleverWASM ms | New ratio | Faster rounds vs control |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `core/sieve` | 7.527977 | 7.293368 | −3.1% | 0.044245 | 164.8× | 11/12 |
| `core/sha256` | 1.480433 | 1.394467 | −5.8% | 0.010900 | 127.9× | 12/12 |
| `core/memscan` | 0.703421 | 0.685326 | −2.6% | 0.005230 | 131.0× | 10/12 |

The timing comparison isolates the shared compiler change using the saved
C99 translations from the [original suite](cleverwasm.md). These three
workloads cannot predict the full suite's performance. The [newer memory
adapter](wasm-integer.md) uses different C code. Its results below cover
correctness only.

## Why the compiler can remove shifts

A successful `x >>> n` produces an integer between 0 and 4,294,967,295.
Applying `>>> 0` again leaves that value unchanged. The [shared analysis](../../../src/compiler/word_flow.h)
now keeps this range through copies, private spills and block parameters.
At a join, all reachable inputs must agree, including every loop backedge.
A write that loses the proof, a cleared register or a debugger-visible
binding prevents reuse. The initial operation still performs any required
coercion and can throw.

The [graph writer](../../../src/compiler/zx03.c) attaches the range to each
new dynamic value. It still requires a separate proof of available raw bits
before passing an `i32` on an edge. The nine loop headers retained the same
parameter types. `inspect --graph` showed 73 fewer dynamic logical right
shifts across the three guest bodies. Image sizes include the adapter.

| Guest | Dynamic `>>>` | All intrinsics | ZX04 bytes |
| --- | ---: | ---: | ---: |
| Sieve | 17 → 11 | 67 → 61 | 14,168 → 14,008 |
| SHA-256 | 178 → 118 | 334 → 274 | 37,632 → 36,364 |
| Memory scan | 23 → 16 | 52 → 45 | 12,804 → 12,644 |

An earlier experiment passed explicit `i32` values through all nine loop
headers and specialized arithmetic and comparisons. That version took 6.4%
longer on sieve, 7.4% longer on SHA-256 and 9.0% longer on memory scan.
We discarded it. The [raw data](word-loops.json) includes that separate
comparison under `rejected_explicit_edges`.

## Measurement

On 16 December 2026, the two compiler archives shared 73 of 74 object files.
Only `src-compiler-zx03.c.o` changed. The frozen build included local changes.
The same packager compiled all six images for Linux AOT with the same runtime
helper inputs, runner and providers for each pair. The raw data includes
SHA-256 hashes of the compilers, inputs, images and native libraries.

On logical CPU 31 of an AMD Ryzen 9 9950X, each of 12 rounds ran both ZX04
packages and the original Wasm in cleverWASM's JIT. The six possible process
orders each ran twice. Each fresh process had a 15-second limit. The
[sampler](../../../tests/benchmarks/cleverwasm/run.py) checked all three
warmups and five measured calls against the expected `i32`. Each reported
median covers 60 warm export calls, excluding startup and compilation.
The last column compares within-round medians.

Separate profiles recorded eight calls per guest on each side, 245 compiled
entries per compiler in total and zero interpreted entries. Sieve, SHA-256
and memory scan entered 13, 14 and 13 distinct image functions respectively,
including C99 helpers. These counts exclude the host. No separate module
libraries ran in the timed cases.

## Independent checks

- A fresh build with the newer adapter returned 5,133 for sieve,
  4,113,636,260 for SHA-256 and 1,830,324,660 for memory scan. It entered
  13, 16 and 13 compiled image functions respectively, with no interpreted
  entries.
- A temporary C99 loop with a high-bit accumulator matched Clang 19 on 80
  outputs. Its dynamic logical shifts fell from eight to six. A JavaScript
  probe matched Node on 54 lines including mixed loop inputs, negative zero,
  strings, observable sums and `valueOf` calls. Both ran in portable and AOT
  modes on Linux.
- The [typed checks](../../../tests/benchmarks/typed/README.md) covered 148
  reference lines. Changed C99, Lua, embedded guest and TypeScript callback
  cases matched 21 lines in both Linux modes. The JavaScript and TypeScript
  fixtures covering the other 127 lines were byte-identical to the verified
  images. The changed standalone cases also matched on the web executor in
  Node. The raw data records entered application and module bodies by file.
- Separate Lua and TypeScript callers linked the compiled `words.zx`. Both
  returned 8,388,353 and 2,304,819,213 in portable, AOT and web execution.
