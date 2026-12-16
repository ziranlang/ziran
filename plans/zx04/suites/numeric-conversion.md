# Shared Number conversion for numeric views

Returning an existing Number directly from `property_number` reduced warm
execution time by **6.4%** across six frozen numerical workloads. The linked
TSX and C99 consumer improved by **10.4%** from launch to exit. The adaptive
guest's final 120 actions improved by **3.8%** at the median.

## Shared implementation and semantics

The [runtime helper](../../../src/zx/properties.h) first checks the Number tag.
A Number is already primitive and has no conversion hook. Returning its stored
double avoids the generic primitive, Symbol, BigInt and Number-constructor
conversion work. Signed zero, NaN and infinities retain their existing values.
Other types take the existing conversion path. DataView offsets and writes,
typed-array stores and other numeric consumers share this helper.

The unchanged DataView path still converts the offset before the value, then
refreshes the view and checks live bounds before resolving the address. Method
lookup, prototype edits, accessors, bound calls and conversion exceptions keep
their existing behavior. This change adds no cached method or pointer.

A diagnostic `-pg` build of the shared runtime counted **36,100,686** calls to
`property_number` for the frozen sparse-CG workload. Instrumented timings were
not used as performance evidence. Both production runners used `-O2`. Their
643 dependency hashes differed only at `src/zx/properties.h`.

## Frozen numerical inputs

| Workload | Before ms | After ms | Change | cleverWASM ms | After / cleverWASM | Faster rounds |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `compute/zig-sparse-cg` | 415.347530 | 368.193291 | -11.4% | 0.742241 | 496.1× | 8/8 |
| `polybench/cholesky` | 29.318770 | 26.346249 | -10.1% | 0.045475 | 579.4× | 8/8 |
| `polybench/fdtd-2d` | 25.546561 | 25.181642 | -1.4% | 0.035480 | 709.7× | 5/8 |
| `polybench/ludcmp` | 25.274206 | 23.271866 | -7.9% | 0.053410 | 435.7× | 5/8 |
| `polybench/correlation` | 11.553535 | 11.434331 | -1.0% | 0.023680 | 482.9× | 4/8 |
| `polybench/lu` | 39.309978 | 36.990662 | -5.9% | 0.050280 | 735.7× | 4/8 |

Each side used identical ZX04 bytes, native program libraries and providers
from the saved float follow-up. No adapter or workload changed. Eight rounds
rotated and reversed the process order on CPU 31 of an AMD Ryzen 9 9950X with
the pinned cleverWASM JIT in the same rounds. The existing sampler checked
three warmups and five timed results per process, with a 15-second limit.
Each median covers 40 warm export calls, excluding startup and compilation.
The 6.4% improvement is the geometric mean of candidate/control time ratios.
The large performance gap to cleverWASM remains open.

Profiles validated 13, 23, 22, 23, 22 and 23 distinct compiled guest bodies in
table order. All six profiles had zero interpreted entries. These counts
exclude the native host and cleverWASM JIT.

## Linked and adaptive consumers

| Consumer | Before ms | After ms | Change |
| --- | ---: | ---: | ---: |
| Linked TSX DataView scan and C99 checksum, launch to exit | 123.606 | 110.805 | −10.4% |
| Adaptive TSX guest, final 120 actions, no compilation | 447.329 | 430.216 | −3.8% |
| Adaptive TSX guest, all 240 actions including compilation | 972.518 | 950.058 | −2.3% |
| Small float DataView probe, launch to exit | 81.459 | 81.936 | +0.6% |

The linked consumer derives from the existing typed guest. Each of its two
commands performs 100,000 DataView byte updates over a 256-byte view at offset
one and the unchanged 60,000-step C99 checksum. Eighteen alternating pairs
compare full fresh processes. Profiles entered 13 C99 bodies, three TSX bodies
and two entry-point bodies, with zero interpreted entries. These are linked
application and module bodies; no separately loaded embedded guest is claimed.
The small float probe is essentially unchanged at this measurement resolution.

The adaptive check derives from the existing guest harness. Each action makes
12,000 DataView byte updates. Eight alternating pairs use one image and LLVM
19 provider. An independent native C broker checks every saved state, while
portable and both adaptive executions agree across five guest lifetimes.
Retirement counters confirm compiled `update`, `visit`, `advance` and
`hostedCommand` bodies. The native C host is outside those guest counts.
No code publication occurred during any final-120-action interval. That warm
interval is separate from the full 240-action timer; recorded compilation time
for the 240-action lifetime had medians of 120.322 ms before and 103.992 ms
after. Scheduling affects compilation timings, so no compilation speed claim
is made. Raw guest timings varied substantially under shared-machine load.

## Checks and provenance

Both frozen runners matched Node in portable and native execution for a
52-line probe covering float32/float64, both byte orders, unaligned access,
NaN, infinities, signed zero, live method and prototype replacement, accessors,
bound methods, throwing conversion, buffer resize and transfer. The unchanged
120-line typed edge fixture also passed. The linked output matches the saved
independent scan/checksum reference. LLVM guest compilation and the harness's
exception, delayed compilation, closure, retirement and memory-pressure checks
passed. Source formatting and its check passed.

The [raw evidence](numeric-conversion.json) preserves all samples, outputs,
source probes, scripts, artifact hashes, dependency provenance, guest logs and
module counters. The baseline revision was `542fcf931`, with unrelated local
changes included in its frozen runtime inputs. The runner-input audit isolates
the intended difference despite that shared-checkout state.

These are local Linux x86-64 checks. This follow-up adds no ARMv7, Android,
web, sanitizer or device result. It does not repeat or close the full
162-workload campaign. No installation, release or site deployment was run.
