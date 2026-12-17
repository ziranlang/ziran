# Passing 64-bit integers to private C99 functions

The new compiler reduced the warm median for 128-bit division by
**29.5%** and for 256-bit arithmetic by **14.6%**.
These two workloads pass millions of 64-bit values to small C99 functions.
The two controls produced identical ZX01 images and native libraries across
builds. Their timing changes show the variation observed with unchanged code.

| Workload | Before ms | After ms | Median change | Faster rounds | p95 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| `compute/as-bignum-u128-div` | 493.071 | 347.385 | −29.5% | 4/4 | 1246.983 → 1063.281 |
| `compute/as-bignum-u256` | 65.872 | 56.241 | −14.6% | 4/4 | 104.277 → 91.896 |
| `crypto/xxhash-xxh64` | 94.085 | 94.208 | +0.1% | 2/4 | 95.937 → 95.611 |
| `serialization/zig-base64-codec` | 328.561 | 342.031 | +4.1% | 0/4 | 329.995 → 347.327 |

This experiment compares two ZX01 compilers. It does not change the
[earlier comparison against cleverWASM](cleverwasm-wide.md). The separate
65-workload run and eleven additional workloads use the compiler built from
[1495e256](https://git.waozi.xyz/ziran/ziran/commit/1495e25669ddc76b6d6fc29bfc874e6d106c571e),
which matches the control in this experiment.

## What changed

The [compiler](../../../src/compiler/c99/lower.c) passes the low and high words
of each 64-bit integer in separate number slots. A direct call can use both
words without allocating an object just to read them back in the callee.
The callee owns both registers and can update its copy of the argument.
The return convention, runtime checks and native frame rules stay unchanged.

The compiler first checks all uses of a private function in the translation
unit. A reference used as a value, including a callback in a static initializer,
keeps the original calling convention. Eligible functions have at most four
integer parameters, none volatile or address-taken. Variadic functions,
externally visible functions and code with nonlocal jumps keep their existing
signatures. No body is duplicated.

## Profiles and sizes

| Workload | Objects | Collections | ZX01 bytes | Native bytes | Entered bodies |
| --- | ---: | ---: | ---: | ---: | ---: |
| `as-bignum-u128-div` | 11,847,292 → 5,279,524 | 139 → 66 | 195,888 → 194,568 | 585,320 → 581,224 | 29 |
| `as-bignum-u256` | 1,888,728 → 864,536 | 84 → 40 | 219,252 → 218,244 | 708,136 → 708,136 | 27 |
| `xxhash-xxh64` | 290 → 290 | 2 → 2 | 103,604 → 103,604 | 293,944 → 293,944 | 13 |
| `zig-base64-codec` | 182 → 182 | 2 → 2 | 203,856 → 203,856 | 658,688 → 658,688 | 18 |

Each build recorded 11,855,403 compiled entries in
87 bodies summed across images, with zero interpreted entries.
Counts include the C99 adapter and exclude the host. The 128-bit and 256-bit
programs passed 6,567,768 and 1,024,192 wide arguments
respectively through the changed signatures. Both compilers executed the same
number of calls to each function. Total image size was 722,600 → 720,272 bytes,
and total native library size was 2,246,088 → 2,241,992 bytes.

## Checks and timing

The [regression suite](../../../tests/coverage/behavior/wide_locals.mjs)
checks 791 C99 and 11 TypeScript results on each of the interpreter, portable
runner and native runner. The [new fixture](../../../tests/coverage/behavior/wide_arguments.c)
covers signed inputs, mutation, recursion, argument evaluation, callbacks and
addressable parameters. A separate generated test matched 4,160 host C99
outputs on each interpreter and checked 64 candidate signatures, including
five-parameter functions outside the optimization limit.

At one and 4,097 iterations a direct-call loop allocated 31 and 12,319 objects
before the change. It allocated 28 at either length afterward. A function
pointer version kept its original 35 and 12,323 allocations.

Both compilers include the [wide return change](wide-returns.md). Replacing
only the C99 lowering object in the same 74-unit archive reproduced the
control compiler byte for byte. Both sides used the same frozen SDK, Linux
runner, generated C99 sources, inputs and expected 32-bit results. The final checkout produced the same four ZX01 images. Timings refer to the frozen binaries.

Four pairs of fresh processes alternated order on CPU 31. Each process
validated three warmups and five timed export calls within 15 seconds. The
median and nearest-rank p95 use 20 timed calls per build per input. Faster
rounds compare the five-call medians within each pair. Execution and heap
profiles each ran in a separate eight-call process outside the timed samples.
The [raw report](wide-arguments.json) includes all 160 warm timings, source and
binary hashes, individual entered functions, signatures and counters.
