# Keeping 64-bit C99 locals in registers

Warm export calls took **67.3% less time** across three allocation-heavy
workloads on 16 December 2026. This is the geometric mean of the three
ratios of new to previous ZX01 median times. The new compiler lowered the
median in all 12 paired rounds.

| Workload | Before ms | After ms | Time change | Allocation change | Faster rounds |
| --- | ---: | ---: | ---: | ---: | ---: |
| `crypto/xxhash-xxh64` | 505.45 | 119.22 | −76.4% | −94.5% | 4/4 |
| `compute/as-bignum-u256` | 191.58 | 68.01 | −64.5% | −88.7% | 4/4 |
| `compute/as-bignum-u128-div` | 1,258.47 | 526.71 | −58.1% | −72.8% | 4/4 |

## Why the first change missed some allocations

The [C99 compiler](../../../src/compiler/c99/lower.c) previously represented a
64-bit integer as an object with `lo` and `hi` properties, even for a local
copy. It now uses two registers for a local integer when no code takes its
address. Reading it snapshots the two words. Operations on the result can
read those words directly. Calls, returns and addressable storage keep their
existing representations.

The [shared compiler](../../../src/compiler/zx03.c) can then discard an object
when its fields have already been evaluated and the result has no reader.
A first prototype kept every allocation whose register number appeared on
any control-flow edge in the function. That rule retained objects in loops
where another statement reused the same register. In unsigned 128-bit
division it **increased** allocations from 43.63 million to 54.84 million.
The final check uses reads of the current definition and the live values at
both successors of its block. It preserves debugger-visible bindings and
field side effects.

| Workload | Objects before | First prototype | Objects after | Collections before → after | ZX01 bytes before → after |
| --- | ---: | ---: | ---: | ---: | ---: |
| xxHash64 | 47,276,042 | 23,646,498 | 2,621,842 | 356 → 21 | 102,480 → 96,084 |
| u256 | 16,768,930 | 9,440,832 | 1,888,728 | 719 → 84 | 222,916 → 219,252 |
| u128 division | 43,630,270 | 54,840,492 | 11,847,292 | 509 → 139 | 191,940 → 195,888 |

Heap counters cover one separate eight-call process per image, including
startup. The u128 division image grew by 3,948 bytes. All three profiles still
show substantial allocation. For example, a value returned from a C99 helper
can still require an object.

## Measurement and reproduction

The [raw samples and profiles](wide-locals.json) identify the original Wasm,
adapted C99, image, native program, compiler and runner by SHA-256. The inputs
are indices 48, 28 and 27 in the [fixed cohort](cleverwasm-recheck.md). All
three ZX01 medians had risen in that run and the allocation profiles showed
heavy use of the heap. This selected group measures the compiler change on
those inputs only. The [earlier 65-workload run](cleverwasm-recheck.md) measured
277.79×. This experiment ran no new cleverWASM trials.

The two builds used identical C99 sources from the [benchmark adapter](../../../tests/benchmarks/cleverwasm/README.md),
SDK inputs and Linux runner. The source snapshots include concurrent work.
Of 544 scanned files under `src`, three compiler files changed for this
optimization and three changed in the Python frontend. These C99 workloads
do not import Python. The original and final compiler hashes identify the
actual builds. The intermediate prototype was profiled only.

For each version, build the same `bench.c` into a ZX01 image, package it and
check the packaged bytes and native library with `run.check`. Profile the
heap separately with `ZIRAN_HEAP_PROFILE`. Run the two packages on Linux
CPU 31 of an AMD Ryzen 9 9950X, alternating first position over four pairs of
fresh processes. Use `run.sample` with a 15-second process limit, three
warmups and five measured export calls. Every call must return the expected
i32. Each median uses 20 measured calls. Profiling, compilation, startup and
output are outside the timed intervals.

Separate execution profiles matched by function ID across all three builds.
The 14, 27 and 29 distinct entered bodies include the C99 adapter and helpers.
Each version recorded 14,476,559 compiled entries across the three images
and zero interpreted entries. These counts exclude the native host.

Run `node tests/coverage/behavior/wide_locals.mjs` to compare 132 arithmetic
outputs with host C99 and check 11 TypeScript observations on the interpreter,
portable runtime and native backend. The test also checks both words of a loop
result against BigInt and compares heap use in the interpreter. One iteration
and 4,097 iterations each allocated 27 objects for the whole process.
