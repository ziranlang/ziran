# Returning 64-bit integers from small C99 helpers

With the caller size check, xxHash64's warm median fell **15.4%**.
Its ZX04 image grew by 7,520 bytes. The other three programs produced byte-identical
ZX04 images and native libraries with either compiler. Their timing changes
show the size of run-to-run variation on these inputs. The geometric mean of
the four after-to-before ratios was 0.9689.

| Workload | Before ms | After ms | Change | Faster rounds |
| --- | ---: | ---: | ---: | ---: |
| `crypto/xxhash-xxh64` | 114.623 | 96.944 | −15.4% | 4/4 |
| `serialization/zig-base64-codec` | 345.706 | 346.498 | +0.2% | 0/4 |
| `compute/as-bignum-u128-div` | 510.104 | 521.629 | +2.3% | 1/4 |
| `compute/as-bignum-u256` | 66.881 | 67.994 | +1.7% | 1/4 |

This compares two ZX04 compilers. The [65 paired results against cleverWASM](cleverwasm-wide.md)
remain a separate measurement.

## Where the work went

In the previous campaign xxHash64 had the largest median gap to cleverWASM.
A separate CPU profile put 42 of 272 samples in a helper that joins two
32-bit loads. It ran 2,621,440 times in eight export calls. That process
allocated 2,621,842 objects and spent 123 ms collecting garbage.

The [C99 compiler](../../../src/compiler/c99/lower.c) can now expand a small
static function with a single return expression at a direct call. It copies
each converted argument into a fresh register once, including arguments the
function ignores. The [existing pair representation](wide-locals.md) keeps the
low and high words available to the caller. Escaping values retain their
object representation. Function pointers keep a callable body.

The compiler accepts up to four narrow integer parameters whose addresses
are never taken and a maximum of 64 expression nodes. It counts the return
expression and parameter copies at each eligible call before emitting the
caller. If the total exceeds 512 it keeps all calls there. Nested expansions,
direct recursion, variadic functions and units with nonlocal jumps keep
their calls. Native frame and garbage collector rules are unchanged.

| Workload | Objects | Collections | ZX04 bytes | Entered bodies |
| --- | ---: | ---: | ---: | ---: |
| `xxhash-xxh64` | 2,621,842 → 290 | 21 → 2 | 96,084 → 103,604 | 14 → 13 |
| `zig-base64-codec` | 182 → 182 | 2 → 2 | 203,856 → 203,856 | 18 → 18 |
| `as-bignum-u128-div` | 11,847,292 → 11,847,292 | 139 → 139 | 195,888 → 195,888 | 29 → 29 |
| `as-bignum-u256` | 1,888,728 → 1,888,728 | 84 → 84 | 219,252 → 219,252 | 27 → 27 |

Profiles recorded 14,476,843 compiled entries before and 11,855,403 after,
with zero interpreted entries either way. Entered bodies count distinct IDs
per image including the C99 adapter and excluding the host. All 2,621,440
eliminated calls were in xxHash64. The four ZX04 images grew from
715,080 to 722,600 bytes (+1.1%). Native libraries grew from
2,229,736 to 2,246,088 bytes (+0.7%).

## Why the compiler checks the entire caller

An earlier prototype expanded sites in source order until it ran out of
budget. Large functions kept many calls and gained substantial extra code.
Both large integer programs slowed down despite fewer allocations overall.

| Workload | Control ms | Prototype ms | Change | Native bytes added |
| --- | ---: | ---: | ---: | ---: |
| `xxhash-xxh64` | 123.406 | 105.228 | −14.7% | +16,352 |
| `zig-base64-codec` | 431.852 | 421.573 | −2.4% | +0 |
| `as-bignum-u128-div` | 505.718 | 575.535 | +13.8% | +102,400 |
| `as-bignum-u256` | 71.213 | 74.167 | +4.1% | +94,208 |

The prototype's geometric mean ratio was 0.9966. Each experiment used
its own control. The second experiment included the [scratch clearing change](https://git.waozi.xyz/ziran/ziran/commit/354e3847514d61d1501731704527b7ed8c7f7724)
on both sides. Compare within each table because the runner changed between
experiments. The two large integer workloads still need separate optimization.

## Checks and reproduction

The [raw samples and profiles](wide-returns.json) retain both experiments,
including the first under `prototype`. Build the same adapted C99 sources
for indices 48, 141, 27 and 28 from the [benchmark harness](../../../tests/benchmarks/cleverwasm/README.md)
with each compiler. Verify the packaged images and expected i32 results
using `run.check`. Each comparison used one SDK and one Linux runner.
Of 567 inputs scanned for the second comparison, only `src/compiler/c99/lower.c`
and `src/compiler/c99/c99.h` changed between captures.

Use `run.sample` on CPU 31 of an AMD Ryzen 9 9950X, alternating first position
across four pairs of fresh processes per workload. Keep the 15-second process
limit. Check every result, including three warmups, then record five calls
per process. Each median includes 20 measurements. Compilation, launch,
printing and profiling are outside the timed intervals. Heap and function
entry profiles each cover a separate eight-call process including startup.

`node tests/coverage/behavior/wide_locals.mjs` checks 338 new observations
against a host C99 executable plus the previous 132 C99 and 11 TypeScript
observations on the interpreter, portable runner and native code. A separate
loop checks both words against BigInt at 1 and 4,097 iterations and requires
constant allocation counts for a local addend and for a helper call. A
large caller must execute all 80 helper calls and return the expected sum.
