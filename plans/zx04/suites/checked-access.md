# Checked byte updates in ZX04 LLVM bodies

Reusing a checked `Uint8Array` element cut elapsed time by **71.0%** in an
embedded guest and **37.1%** in a linked TypeScript and C99 program. The
three packed-memory workloads improved by **1.4%** overall. Their geometric
mean time ratio to cleverWASM fell from **180.64× to 178.11×**.

## Which checks are shared

The [pinned JIT](cleverwasm.md) keeps a memory base and a signed access
limit in `upstream/jit/x86_64_jit.h`. Its optimizer proves when a repeated
access can reuse a check. ZX04 can change the backing store during a
coercion, so the [LLVM emitter](../../../src/compiler/llvm.c) keeps one
checked address only from a read to a write of the same base and index
registers in a straight line. Only copies, number literals and binary
operations may intervene. A dynamic arithmetic exit clears the address
before calling the runtime. A jump target, overwritten operand, other call,
loop backedge or Lua debug scope rules out the pair.

The [shared helper](../../../src/zx/compiled.c) checks the attached view,
its live offset and length, the element kind and an exact in-bounds numeric
index. A proven integer result supplies the low byte of the write. Other
cases retain the original property and conversion behavior. The normal
array path separately skips redundant range and round-trip tests for a
proven unsigned key. It still excludes `UINT32_MAX`, special arrays, side
records, holes and indices outside the live length.

## Guest and application measurements

| Workload | Control ms | New ms | Faster pairs |
| --- | ---: | ---: | ---: |
| Embedded TSX guest, 240 actions | 398.527 | 115.498 | 8/8 |
| Linked TSX scan and C99 checksum | 57.231 | 35.995 | 18/18 |
| Lua calling the C99 checksum | 16.578 | 16.115 | 16/18 |
| C99 word and byte aliases | 17.909 | 17.822 | 11/18 |
| TypeScript callbacks and C99 hex encoding | 59.104 | 58.415 | 15/18 |
| TypeScript numeric and byte loops | 48.068 | 47.780 | 11/18 |

The embedded row uses the [guest harness](../../../tests/benchmarks/guest)
with a temporary change to `update` and its independent C broker. Each action
updates a 256-byte subarray at offset one for 12,000 iterations. Both adaptive
hosts used the same runtime object, LLVM 19 library and image. Eight pairs
alternated process order. The timer includes guest warmup and compilation
during the actions. Retirement counters showed **232–233 compiled calls**
to the new guest `update` per 240 actions, alongside `visit`, `advance` and
`hostedCommand`. The host itself is native C. Portable execution and both
adaptive hosts agreed on every saved state across five guest lifetimes.
The harness also checked delayed compilation, exceptions, closure and memory
pressure. Median peak RSS was 64,138 KiB before and 64,246 KiB after.

The remaining rows time whole Linux AOT processes. A small entry point
links the existing [typed guest](../../../tests/benchmarks/typed/guest.tsx)
image and calls `hostedCommand` twice. Each call performs 100,000 byte
updates and a 60,000-step C99 checksum. The checked read with the ordinary
write took **41.096 ms**. Reusing the address for the write saved another
**12.4%**, winning all 18 comparisons with that build. The linked profile
entered two entry-point bodies, three TSX bodies including `scan` twice,
and 13 C99 bodies. Lua entered one app body and 13 C99 bodies. The hex
case entered seven app bodies, one TypeScript wrapper and ten C99 module
bodies. No interpreted entries appeared in the AOT profiles.

## Matched numerical workloads

| Workload | Control ms | New ms | cleverWASM ms | New ratio | Faster rounds vs control |
| --- | ---: | ---: | ---: | ---: | ---: |
| `core/sieve` | 7.197051 | 7.166670 | 0.043240 | 165.7× | 12/18 |
| `core/sha256` | 1.774034 | 1.768549 | 0.010865 | 162.8× | 10/18 |
| `core/memscan` | 1.129992 | 1.091188 | 0.005210 | 209.4× | 15/18 |

These C99 images store packed words in ordinary arrays. They exercised the
unsigned index optimization at 23, 61 and 33 static sites respectively,
with no paired byte stores. Memory scan improved by 3.4%. Changes below
0.5% on sieve and SHA-256 are too small to distinguish confidently from
noise. Each guest export ran eight times in the separate profiles. The
three images entered 13, 16 and 13 distinct compiled bodies respectively,
including helpers, with 246 compiled entries and zero interpreted entries.
The host and cleverWASM JIT are outside these counts.

## Reproduction and checks

The [raw samples](checked-access.json) include the temporary probe sources,
guest source differences, hashes, module counts and process orders. On
16 December 2026 the frozen compiler archive included local changes. Only
the LLVM emitter object differed between builds. Each pair used identical
ZX04 bytes and providers, the same runner and Clang 19 at `-O2`. The
numerical images used the adapter at `92feb8cce`. Comparisons with the
[earlier word-loop measurements](word-loops.md) use different input images.

On CPU 31 of an AMD Ryzen 9 9950X, 18 rounds ran all six process orders
three times. The [sampler](../../../tests/benchmarks/cleverwasm/run.py)
checked three warmups and five timed export results per process with a
15-second limit. Each numerical median covers 90 timed calls per engine,
excluding startup and compilation. For the linked AOT row the third build
used only the checked read. The other AOT pairs omit the third process.

Fresh packages passed portable and AOT output checks for the linked program,
120 existing edge cases and 59 additional outputs checked against Node.
The probes cover offset and length changes, transfer, signed zero, fractional
and out-of-range keys, wider and clamped views, operand replacement, holes,
accessors, proxies and throwing conversions. LLVM verification, ARMv7 object
generation and Linux runs with AddressSanitizer and UndefinedBehaviorSanitizer
on the AOT libraries passed for the linked program and both probes. ARMv7
was compile-only. No device measurements are included.
