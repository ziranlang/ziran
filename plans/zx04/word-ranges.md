# Integer conversions, mutable views and field lookups

## Decision

Keep the ZX03 encoding for these workloads. The reopened graph can already
name an earlier value, and existing numeric views preserve the required
ownership and mutation semantics. The graph loses static information at a
call. A checked specialization can recover that information for the duration
of a proven interval. An incompatible type would need to demonstrate a gain
beyond that approach before requiring all apps to rebuild.

## Integer ranges

`src/compiler/c99/lower.c` emits `>>> 0` for unsigned conversion and
`& 4294967295` for signed conversion. A byte load first computes a word index
and lane, shifts the word and masks the result. The [shared compiler pass](../../src/compiler/word_range.h)
tracks signed and unsigned representability separately and records which
bits could be set. It forwards a value through a conversion only if the
conversion cannot change its value or trigger a coercion. A negative zero
is never a canonical integer. An unknown input still undergoes its first
conversion. Two unknown operands may both produce BigInts.

The C99 probe initialized 2,048 bytes to `(13*i + 7) & 255`. On each of 160
passes it changed byte `(5*n) & 2047` to `n + 1`, then counted ASCII digits
from offset `n & 7` through the last byte. The output was 13,555. In the
reopened `scan`, two unsigned initializations, one repeated mask and one
repeated unsigned conversion disappeared. The function went from 59 to 54
decoded instructions, including one fewer constant. Four generic reads remain.

A TypeScript probe mixed variable shifts and signed and unsigned masks for
300,000 calls. `mix` went from 26 to 19 instructions and the sum was
212,900,525,598. The C and TypeScript probes matched system C99 and Node
respectively on the native portable executor, the web executor in Node and
packaged AOT. A further 2,183 lines of output matched for signed boundaries,
negative zero, fractional and nonfinite numbers, shift counts, `valueOf`
side effects, BigInts and a mixed-type exception.

Nine alternating pairs per row ran on Linux x86-64, logical CPU 31. Each
measurement starts a process and captures its output. All 36 pairs improved.
Both AOT packages used the candidate packager and the same runtime. Separate
profiles counted 327,319 compiled entries across 16 C bodies and 300,002
across three TypeScript bodies, with zero interpreted entries. These counts
exclude the host. The C image shrank from 140,620 to 137,676 bytes and the
TypeScript image from 2,100 to 1,904 bytes.

| Workload | Before median (ms) | After median (ms) |
| --- | ---: | ---: |
| C99 scan, portable | 156.410 | 150.008 |
| C99 scan, AOT | 52.695 | 48.173 |
| TypeScript mix, portable | 97.970 | 75.002 |
| TypeScript mix, AOT | 18.527 | 15.969 |

## Views across a callback

The C99 pointer is a block and a byte offset. Integer-only static data can
use a `Uint32Array` inside the block. Mixed storage needs tagged slots. The
allocation can be detached from the block by `free`. Neither the block nor
an arbitrary `object` parameter proves a particular extent or element type.
In particular, the memory operations in the design document are not all
implemented in `src/zx/ops03.h`. A byte literal has no mutable owner, and an
ordinary growable array does not guarantee homogeneous elements.

A second probe passed a `Uint8Array`, an index and a callback to a function
that reads the same index on either side of the call. `inspect --graph`
reported `object`, `f64`, `fn` and separate `get` operations. The runtime
knows the buffer, kind, offset, width and whether the length tracks resizing.
The native interpreter, AOT and the web executor all matched Node on 28
outputs with an eight-byte resizable buffer and a maximum of 16 bytes.

- A write through a subarray reached the fixed view and the overlapping
  16-bit view. A snapshot from `slice` kept the original byte.
- An empty end slice was valid. A misaligned 16-bit constructor and an
  excessive length failed. An unaligned little-endian `DataView` write
  succeeded. An out-of-range write left the last byte intact.
- Shrinking to five bytes made the fixed view out of bounds. The tracking
  view retained three bytes. Growing to ten restored the fixed view and
  exposed zeroed bytes. Transferring the owner detached the old views.

Require an actual kind and ownership check, use `offset <= size` and
`count <= (size - offset) / width` before computing addresses, and retain
an owner root. Revalidate after any call that may detach, resize or replace
storage. A load cannot move ahead of a failing check or across a possible
write. A fixed view alone cannot justify keeping a raw pointer across a call.
The checker rejected the same constructor with `b` annotated `any` as
TS2345. The executed probe used the inferred `ArrayBuffer` type.

## Shovey

The two campaign images were identical. All 176 levels matched the
[first experiment](first-pass.md), including the board digest. The AOT profile
recorded 1,800,602 compiled entries in 99 bodies and no interpreted entries.
This pass provides no evidence of a game speedup.

A temporary instrumented AOT library bracketed each `zx_builder_get` in
`rules.ShoveyByte` with `CLOCK_MONOTONIC_RAW` reads. Each site subtracted
the mean of the adjacent empty intervals. This excludes key materialization.
Nine replays reproduced the same output. The median sum was **9.06 ms** per
campaign. The timing overhead is large relative to each operation. Treat
these numbers as estimates and measure any change again without probes.

| Field | First reads | Median ns/read | Second reads | Median ns/read |
| --- | ---: | ---: | ---: | ---: |
| `ShoveyDigit` | 253,440 | 4.93 | 253,434 | 4.47 |
| `string` | 253,440 | 8.37 | 253,434 | 5.82 |
| `byte` | 253,440 | 6.60 | 253,434 | 5.54 |

The differing counts show why function entries cannot stand in for successful
guards. Only a path that proves there is no callback or write can forward
these reads. General Lua calls can replace the fields. Even eliminating all
six reads would address only a small share of the measured logic gap.

## Reproduction

The working tree started at `42d8e130fa5edb7ab8b55f509b2fe809f8ab6560`
with concurrent changes. The digests below identify the exact binaries and
images. `make check` and all 476 C99 cases passed. The sampled conformance
run (`--limit 16 --iterations 24`) passed 2,548 checks. Both compilers reported TS2322 before
TS2353 for `bad-discriminant`, where the reference expected TS2353 first.

```text
before                          0751bbf035a326f69f2009e5bceb819ca7117b2c5c90e2605d0f924e5b14e974
after                           53e87b7a130b9ceed763c2949d636911f325ae4cd734d8f5f3ecb715a3239bb5
ziran-run                       38ec4af25d64622e638a0237cd8b459ecfb4a59dceba294d8125267878a55c3c
scan-before.zx                  a09eba5911973bf4022d14775a27ef97525958724959588482e8633502e60e1f
scan-after.zx                   39f666c46fce764d5f0a3bb3b77a8f23f490aefc71c0ee9d26408d4b61651ce8
logic-before.zx                 846c5836c8f07067bd84defe4f21c18ca160f3475ae8d80743f5a0274a3c28c8
logic-after.zx                  4f66c0a3522e951ff552d16e09f4ef8a5498072e4ccc3c359382a790a24c1d28
views.zx                        2062d0154bee5039100bbddb186ffb96e5aaecc851ee9538df7478a023e44469
campaign-after.zx               022f172a301413422bdb40c922b451fc8c220882b311e0e7d7e4a01705ca196a
scan-before-player/program.so   05ff45baf2cc5c8c66419395fb28737a1de07ee72fad1559689ec829d60a27f9
scan-after-player/program.so    36752b6ca533ec785434b09ccb0cd418dea6a02f5ca386ea5900959a7820136a
logic-before-player/program.so  ed000910606b255b6ae384405840d94f5105aa4d43bcf654cfc887fd9fa5e360
logic-after-player/program.so   940d8709c49fcbe6a6377efa6886476d00940f864df0fa95009e02c058e8420a

Elapsed ms in pair order
scan portable before 155.818 156.587 156.410 154.093 156.839 155.723 161.492 158.195 155.242
scan portable after 150.008 149.861 151.927 147.588 149.816 152.538 151.653 150.964 148.781
scan aot before 53.163 53.383 52.479 53.230 53.035 52.206 52.586 52.601 52.695
scan aot after 48.835 48.568 48.666 47.789 48.156 48.173 48.119 48.238 48.126
logic portable before 95.985 97.770 97.970 98.657 97.963 98.183 97.255 98.303 98.421
logic portable after 75.107 74.005 76.055 74.386 75.167 75.002 75.375 74.971 74.800
logic aot before 18.864 18.701 18.296 18.621 18.413 18.380 18.464 18.527 18.585
logic aot after 16.081 16.111 16.040 15.969 16.031 15.649 15.867 15.738 15.931

Corrected sum of six lookup sites per replay (ms)
8.669 9.161 9.152 9.203 8.986 9.062 9.195 8.969 8.770
```
