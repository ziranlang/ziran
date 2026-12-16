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

## Remainder and call costs

The [raw measurements](remainder-samples.json) cover three separate sets of
16 rotating process launches per variant on Linux x86-64. Each launch had
to reproduce every output. Compare variants within a set. The checkout was
under concurrent development. Image, runner and library hashes identify the
measured artifacts. All times are milliseconds through process exit.

First, change one group of functions at a time in the numeric benchmark's
generated C. Reuse the captured driver and the typed C objects from the same
reopened graph. The driver has eight dynamic remainder sites, six inside its
200,000-iteration arithmetic loop. The two calls in `difference` go to
`poly`. The indirect call in `apply` goes to either `poly` or `delta`.

| Experiment | Median | Wins over base |
| --- | ---: | ---: |
| Unchanged driver and ordinary SDK calls | 43.461 | |
| Inline Number checks and `fmod` at the eight sites | 43.099 | 11/16 |
| Also use integer remainder for exact unsigned words | 38.490 | 16/16 |
| Only typed `poly` and `delta` | 47.805 | 1/16 |
| Both leaves and typed `difference` | 37.202 | 16/16 |
| Both leaves and typed `apply` | 39.965 | 14/16 |
| Both leaves and both typed callers | 31.894 | 15/16 |
| All four typed bodies plus the integer remainder experiment | 26.129 | 16/16 |

The leaf wrappers alone increased costs. Lowering callers together with their
callees lets the internal calls pass doubles directly. These experiments
change both the wrapper traffic and the generated bodies. They do not give
an isolated cost per call. The driver with experimental wrappers stays in
the lab.

Next, compare the actual SDK before and after changing Number remainder. The
first implementation converted exact positive words to integers and used
`fmod` otherwise. It regressed packaged Adler-32 from 20.675 to 24.418 ms,
winning just one pair. The retained implementation first checks whether a
nonnegative dividend is below a positive divisor or needs one subtraction.
This preserves negative zero and avoids division for both Adler accumulators.
Larger exact positive words use integer remainder. Other cases still use
`fmod`. Coercion, BigInt and language-specific floor operations are unchanged.

| SDK workload | Before | With reduction | Wins |
| --- | ---: | ---: | ---: |
| Numeric, portable | 149.883 | 148.412 | 12/16 |
| Numeric, packaged C | 43.103 | 41.265 | 14/16 |
| Adler-32, portable | 68.043 | 52.735 | 16/16 |
| Adler-32, packaged C | 20.715 | 14.360 | 16/16 |

Both workloads kept identical generated C across each pair of builds. The
numeric library itself was identical. Its dynamic remainder calls enter the
runner. The checksum library incorporates the shared helper in a guarded loop.
For this checksum, fill a 65,536-byte view at offset seven with `(i*17+3)%256`
using view indices, set byte 151 to each round from 0 to 23 and sum the 24
Adler-32 values. Node, zlib and ZX agreed on 42,129,994,452. The earlier
[scan experiment](native-probe.md) filled the backing store before slicing.

A separate 537-line comparison against Node covered signed zeros, infinities,
NaNs, fractional operands, integer boundaries, loops and observable coercion.
Portable web, portable C and packaged C agreed. With undefined behavior and
float-cast overflow sanitizers enabled, 1.2 million comparisons matched `fmod`
bit for bit or returned NaN on both sides. No Shovey timing follows from
these Number workloads.

## Retiring a live entry

The [retirement runs](retirement-samples.json) request removal inside a
callback while the caller still needs its generated return address. The
adapter immediately unpublishes the entry. It frees the code on a later
dispatch only when no visitor remains on the runtime frame chain. Checking
live frames also handles an exception that bypasses a normal C return.
The last-call case releases the handle in the library destructor.

| Request during | Compiled visits | Later portable visits | Deferrals | Released by |
| --- | ---: | ---: | ---: | --- |
| Throwing callback | 28 | 20,485 | 0 | Next dispatch |
| Callback that makes the visitor throw | 29 | 20,484 | 0 | Next dispatch |
| Callback about to reenter | 30 | 20,483 | 1 | Next outer dispatch |
| Nested callback | 31 | 20,482 | 0 | Next outer dispatch |
| Last callback | 20,029 | 0 | 0 | Process shutdown |

Each process began with 128 portable visits. The last process also had 484
portable visits for changed targets before removal. All five processes
matched the Node reference, including 20,641 visits, both sets of 646
exceptions, 641 nested calls, checksum and retained object data. The
recursive dispatch in the third row took the portable path while its
compiled caller was still live. No new compiled call entered after removal.

In a separate six-round timing run without removal, adaptive execution took
103.491 ms against 102.913 ms for the SDK and won three pairs. The ordinary
profiles again covered seven application and 11 of 12 imported bodies. Only
the visitor used the experimental backend. The numeric check covered all
seven bodies with five eligible for direct lowering. Native C, original Wasm
and both ARM64 object checks under QEMU agreed with their references.

These checks cover one synchronous runtime on Linux x86-64. A suspended
frame may be absent from the active chain. A production design must account
for suspended tasks and host-held references before reclaiming code, and
verify guest shutdown while the embedding process stays alive. Production
execution defaults remain unchanged.
