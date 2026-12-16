# Calls across a native boundary

**Keep the SDK's generated C and portable executor.** The direct C, LLVM and
Cranelift implementations ran close together on two workloads. Choosing a
new code generator does not yet justify the extra toolchain. The biggest
remaining difference on the numeric example is between a fully optimized
source program and one whose driver still crosses ZX call boundaries.
Measure those boundaries individually before attributing that difference.

## Matched images

The [harness](../../tests/benchmarks/backends/README.md) used Linux x86-64,
Clang 19, Cranelift 0.116.1 and Node 22 on the same host as the [initial
comparison](native-probe.md). The [samples](reentry-samples.json) identify
each image, runner, library and ARM64 check by digest. Both images used the
same runner. Columns show median launch-to-exit milliseconds from 12 rotating
process launches per mode. Wins compare with the SDK in the same rotation.

| Implementation | Numeric | Wins | Callbacks | Wins |
| --- | ---: | ---: | ---: | ---: |
| SDK generated C | 42.657 | | 112.060 | |
| Typed C scan alone | 44.537 | 2/12 | | |
| Typed C | 31.741 | 12/12 | 108.151 | 8/12 |
| Direct LLVM | 31.888 | 12/12 | 107.853 | 8/12 |
| Cranelift AOT | 32.131 | 12/12 | 112.281 | 5/12 |
| Cranelift JIT at load | 33.028 | 12/12 | 113.939 | 5/12 |
| Adaptive Cranelift | | | 110.572 | 6/12 |

The numeric image has seven bodies, all executed. Five were eligible for
direct lowering. The initializer and driver stayed in generated C. The SDK
already checks eligible byte ranges once per batch. Replacing only the scan
now cost 4.4% at the median. Replacing the four arithmetic and call bodies as
well cut the median by 25.6% compared with the SDK. No module was imported.

The generated driver still loads four globals, invokes three functions and
uses six dynamic remainder operations per iteration in the main arithmetic
loop. It also checks for collection between operations. Both x86-64 visitor
objects have four indirect call sites and a conditional branch separating the
read from the throw. Inspect these separately when measuring call overhead.

The independent source control compiles the same operations in one C file
with Clang at `-O2` for both targets. Native C took 3.726 ms through exit
and original Wasm on Node took 37.974 ms. With startup excluded, 12 calls
after five warmups took 2.318 and 2.369 ms respectively. All seven outputs
matched. These controls allow the compiler to see the whole driver and use
integer loop counters. They do not isolate the cost of instruction selection.
The warm numbers cannot be compared with ZX launch-to-exit times.

## An allocation that escapes

One of 19 bodies was lowered directly. `visit` allocates an array, calls a
capturing closure, branches on its return value, then throws the array or
reads its mutated first element. The callback retains the array and can
throw an encoded string. The catch handler tests array identity or the exact
string. The other 18 bodies used the SDK C route. All seven application bodies
and 11 of 12 imported module bodies ran. The unused UTF-8 decoder had no
entries. The real C99 byte encoder ran 20,642 times including the final check.
No dynamically loaded function ran.

All modes agreed with Node and both portable executors. There were 20,000
outer calls, 641 recursive visits, 484 callback replacements, 18,708 normal
outer returns and 646 exceptions each from the callback and visitor. The
checksum was 2,760,231 and the last retained array encoded as `4b04`.
Ordinary heap profiles agreed across all six modes on 412,215 allocated
objects, 38,714,972 accounted bytes, 1,221 peak objects and 367 collections.
Accounted bytes exclude compiler memory and do not measure peak process RSS.

## A live change of entry

The adaptive wrapper handled 128 cold visits and 484 changed targets with
the portable body. It dispatched 20,029 visits to one 188-byte Cranelift
function. The wrapper's SDK profile counts all 20,641 entries as native.
The separate tier counts are essential to see the 612 portable executions.
The other application and module bodies stayed compiled throughout.

All 30 additional cold processes reproduced those counts with 78 collections
forced during compiled visits in each process. Compilation took 0.612 ms at
the median, 1.089 ms at p95 and 1.734 ms at worst in this sample. The separate
initial profile took 2.976 ms. There is no hard wall-time limit. The loaded
JIT library adds 4,515,576 bytes before working memory. Neither the measured
pause nor the size is evidence of a win on a phone.

Both LLVM and Cranelift AOT passed freestanding ARM64 checks under QEMU.
Real exception unwinding, collection and recursive entry were tested on
Linux x86-64. This experiment leaves suspension, arbitrary host reentry,
retirement before process exit, Android and the Shovey performance gate open.
