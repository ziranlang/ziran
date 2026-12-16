# Private numeric calls in the shared compiler

Every source build now checks for small, private numeric helpers before
writing the portable image. No target flag is required. An existing image
keeps its original graph until rebuilt from source. The ordinary ZX03
instructions preserve the result across readers, so the encoding stays at
version 3. The backend experiments remain separate from SDK defaults.

## What survives serialization

In the [numeric fixture](../../tests/benchmarks/backends/fixture.ts),
`difference(x, y)` computes `poly(x, y) - poly(y, x)`. Before the change,
the saved graph contained two global reads, two dynamic calls and a dynamic
subtraction. Now `inspect --graph` shows one shared constant, four multiplies,
four adds, an f64 subtraction and a box for the return. The argument order of
the second call is reversed. Both expressions retain that order. `apply` still
accepts a function at runtime and runs with two different targets.

The [inliner](../../src/compiler/inline_number.h) accepts declaration-only
initialization with one store per function. It excludes exports, other writes,
foreign construction or direct entry, captured helpers, async functions and
packed arguments. The entire call must be in one block. The callee and each
argument read must be private, single-use temporaries. Each argument must
already be a proven number, and each parameter must require one. Preflight
checks the entire reachable body before emitting anything. Branches, cell
reads, callbacks, throws and source markers prevent expansion. A helper can
have up to eight arguments, 32 registers and 32 input instructions. Each caller
can add at most 32 constants and arithmetic instructions before local reuse.

## Linux measurements

[Raw samples, profiles, hashes and second workload](inline-samples.json) were
collected on a Ryzen 9 9950X during concurrent SDK development. The starting
revision was `293ca31dc` with local changes. Compare each row within its own
12 alternating pairs on logical CPU 31. Each time includes process launch
through exit. All outputs matched, and every changed sample beat its paired
control. Profiles were collected separately. The runner digest was identical
across these four rows.

| Workload | Mode | Before median, ms | After median, ms | Time saved |
| --- | --- | ---: | ---: | ---: |
| Numeric fixture | Packaged C | 44.656 | 35.338 | 20.9% |
| Numeric fixture | Portable | 150.860 | 128.537 | 14.8% |
| Squared distance | Packaged C | 20.162 | 10.714 | 46.9% |
| Squared distance | Portable | 50.202 | 32.117 | 36.0% |

The numeric image grew from 6,540 to 6,632 bytes. Its seven app bodies all
ran compiled in the package. Entries to `poly` fell from 600,001 to 200,001.
The distance program sums `square(i % 17) + square(i % 23)` through a typed
caller for 200,000 iterations. Its image shrank from 1,880 to 1,840 bytes.
All four bodies ran in the original package. Three ran after optimization,
with no remaining entries to `square`. Both returned 50,597,990. Neither
app imports a module. Neither package recorded interpreted or dynamically
loaded calls. The packaged libraries stayed at 33,056 and 20,352 bytes
respectively. The native host is outside those counts.

For reproduction, use the [backend harness](../../tests/benchmarks/backends/README.md)
with `--arm --originals` and `--arm --effects` separately. For the paired
measurements, build each source on either side of the change. Package the
saved images and use each package's `ziran-run --config launch.json` for AOT.
Use a separate config with the `aot` entry omitted for portable execution.
Check every output against the reference and run `ZIRAN_EXECUTION_PROFILE`
separately. For distance, the JSON includes the TypeScript, C and Node Wasm
sources. Use Clang 19 with the same flags as `original_controls` in `run.py`,
passing 200000 and the round count. Check five warmups and 12 measured calls.

| Original source control | Native process, ms | Node Wasm process, ms | Warm C, ms | Warm Wasm, ms |
| --- | ---: | ---: | ---: | ---: |
| Numeric fixture | 3.088 | 33.809 | 2.209 | 1.829 |
| Squared distance | 1.141 | 31.261 | 0.324 | 0.319 |

These separate controls permit whole-program optimization. Warm calls exclude
startup and output. The distance control shows considerable remaining loop
cost in ZX. These numbers do not establish a game speedup.

## Other execution paths

In a separate rotation, the same numeric image ran in the SDK package,
typed C, LLVM, Cranelift object and JIT modes and with only the scan replaced.
All seven outputs agreed with Node, the portable runner and the web executor
under Node. The two ARM64 object implementations passed the QEMU ABI checks.
Only five of the seven functions used candidate code. Initialization and the
driver stayed in generated C.

The effects run exercised all seven app bodies and 11 of 12 imported module
bodies in the control package, with no interpreted entries. Only the visitor
used candidate code. The adaptive probe counted 128 cold calls, 484 target
misses and 20,029 promoted visits. All 30 stress processes and all five
retirement cases passed. The ordinary SDK does not enable this experiment.
Separate differential checks covered signed zero, NaN, mutable and exported
bindings, callbacks, captures, branching, output and exceptions in packaged C,
the portable runner and the web executor against Node.
