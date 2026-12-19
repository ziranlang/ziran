# ZX01 memory and float checks on Linux

The [162-workload comparison](cleverwasm.md) used the earlier adapter. These
checks use new images. They leave that comparison and its scores unchanged.

The [later paired runs](wasm-views.md) include a completed sparse CG measurement.

## Linear memory

Wasm allows an integer to straddle two words even when the instruction
specifies natural alignment. The old adapter cast a byte address to a wider
C pointer. ZX C99 assumes natural alignment for those pointers. The adapter
now assembles unaligned values in little-endian order. It also stores floats
as IEEE 754 bits so integer and floating-point reads see identical bytes.
This applies to the trusted corpus. General traps and NaN payloads remain
outside the adapter's scope.

A temporary Wasm module checked all eight address offsets, signed extension,
integer writes read back as individual bytes and float reads and writes
through integer memory. The original Wasm reported zero failures. The old
translation reported 122 and the corrected translation reported zero.

The [package checks](wasm-memory.json) covered ten core workloads, ten
previously incorrect results and one previous timeout. Each package had to
return the expected integer on three warmups and five further calls within
15 seconds. Twenty passed with zero interpreted entries, including nine
previously incorrect cases and the terrain workload. Sparse conjugate
gradient returned the correct result on one isolated call but exceeded the
budget for eight calls. It remains unpaired.

## C99 rounding

C99 now uses the existing ZX binary32 operation in place of its software
scaling and rounding loops. This works on the portable and native paths.
A separate C program checked 494 finite inputs including signed zeros,
subnormals, halfway cases and overflow boundaries, plus NaN and infinities.
The host C compiler, Linux interpreter, web runtime in Node and LLVM package
agreed. All 476 existing C behavior checks passed.

The [paired experiment](float-round.json) uses the same corrected adapter
source and runner on CPU 31. Each process timed one export call. The first
pair was discarded and the next eight alternated order. Each profile had
zero interpreted entries. Counts cover translated bodies and their C99
helpers, excluding the host. These ratios compare two ZX01 builds.

| Workload | Earlier median | New median | Compiled bodies before / after | Change |
| --- | ---: | ---: | ---: | ---: |
| AS ray tracer | 1,163.224 ms | 152.901 ms | 23 / 22 | 7.61× faster |
| PolyBench correlation | 316.053 ms | 314.779 ms | 42 / 42 | 1.004× faster |

Correlation mostly uses double precision. Its 0.4% difference provides
little evidence of a speedup on that workload.
