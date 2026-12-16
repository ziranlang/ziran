# What made the byte scan faster

**Keep the production backend choice open.** The largest change came from
recognizing a byte view in a numeric loop. C99 and LLVM produced nearly
identical times when given the same typed operations. The results justify
sharing that optimization between the portable executor and generated C.
They do not justify deleting `zx2c`, adopting a mandatory JIT or changing
the image version.

## Comparison on 15 December 2026

The [reproducible experiment](../../tests/benchmarks/backends/README.md) used
one ZX03 image on Linux x86-64, Ryzen 9 9950X, Clang 19.1.7, Rust 1.85.1,
Cranelift 0.116.1 and Node 22.23.5. The SDK base was `0dbbf610a` with
concurrent local compiler and runtime work. The [measurements](native-samples.json)
include the actual runner and shared object hashes. The two generated C files
differed only at the scan's entry and indexed read. The image SHA-256 was
`cc96771d4d5b7f20f5154fdbd78273af83ed1de2ee4e95abb5cb29eaebfa9b09` throughout.

Each column shows a separate batch of 12 launches per mode, rotating order.
Times are median milliseconds from process start through exit. The fixture
mixes 200,000 rounds of numeric calls with 2,003 scans including empty and
offset views and mutations between calls. This is a small TypeScript workload.
Shovey, full application startup and original Wasm measurements remain separate.

| Packaged execution | Before | After | Directly replaced bodies |
| --- | ---: | ---: | ---: |
| SDK C route | 419.071 | 50.963 | 0/7 |
| Typed C scan alone | 46.581 | 47.815 | 1/7 |
| Typed C | 34.297 | 32.438 | 5/7 |
| Direct LLVM | 34.288 | 32.980 | 5/7 |
| Cranelift objects | 35.395 | 33.776 | 5/7 |
| Cranelift at load | 36.677 | 35.603 | 5/7 |

The scan alone accounted for 96.8% of the pre-change difference between the
SDK and typed C. A separate rotation of eight launches per build put the
portable runner at 635.524 → 159.033 ms and packaged C at 422.717 → 47.635 ms.
Each new sample beat its paired control. The control library grew from 28,896
to 29,048 bytes. Loading the JIT additionally needs a 4,515,176-byte library.
The five Cranelift objects took 1.22 ms to emit in-process in the second batch.
Direct LLVM took 64.84 ms including Clang process startup. These single object
builds cannot predict whole-program compilation time.

Separate execution profiles showed all seven fixture bodies compiled, zero
interpreted entries and zero dynamically loaded calls. There were no imported
module bodies. The five direct wrappers recorded 602,005 entries. An additional
600,001 scalar calls ran through checked machine pointers inside those wrappers,
so the runtime entry count alone understates the work. The two remaining bodies
initialize the fixture and drive the workload through the existing C route.
All seven output lines matched Node, the portable runner and the web executor.
Both AOT candidates passed the standalone ARM64 ABI checks in QEMU. Physical
ARM64 JIT and Android application acceptance remain open.

## What changed in the SDK

The reopened graph has an `object` input and a dynamic `GET`. Previously the
loop required a plain `ZX_ARRAY`. A `Uint8Array` has a separate runtime tag,
so each iteration returned to ordinary property access. Both executors now
recognize a single invariant source on a numeric path. They keep the owner in
the frame and borrow the current offset-adjusted bytes once per batch. The
first version checked each numeric index against the current length and required
an exact integer before loading. The plan caches only
the register number. It excludes joined paths, writes, external calls and
bindings that could invalidate the borrow.

A separate 17-output check compared Node, web execution, portable C and packaged
C on a 9,004-byte resizable buffer. It covered a slice starting at byte two,
negative and fractional keys, negative zero, empty and out-of-range scans,
callbacks writing and shrinking after 5,000 iterations, fixed and tracking
views after regrowth, and a transfer that detached existing views. All agreed.
The callback path stays outside the borrowed region. Every batch reacquires
the view, so no pointer or bounds proof survives an effect.

## Second consumer

A separate Adler-32 implementation summed 24 checksums of a 65,536-byte view
at offset seven. Fill the buffer with `(i * 17 + 3) % 256` and set view byte
151 to each round number starting at zero. The checksum uses two running sums
modulo 65,521. The aggregate was 28,195,989,420 in Python zlib, web execution,
portable C and both packaged variants. Eight rotating launches gave medians of
487.668 → 69.010 ms portable and 389.126 → 24.904 ms packaged. The packaged
comparison used the same runner and identical generated C apart from disabling
the borrow at its single guard site. The portable comparison used the two
frozen runners recorded above. Every pair improved.

## One range check per batch

The follow-up uses the same trace analysis in the portable executor and C
emitter. It requires a leading `i < end` test, an invariant upper bound,
reads only at `i` after that test, and a back edge that adds the literal one.
At entry, `start` must be an integer and `0 <= start < end <= view.length`.
Limiting length to `UINT32_MAX` keeps every increment exact in binary64. A
fractional end is safe because only integer indices below it execute. All
other cases retain the index check at the read.

The [raw range samples](native-samples.json) contain 12 rotating launches per
configuration. Each row compares identical image bytes and expected output.
For packaged C the same runner loaded two libraries built with Clang 19 at
`-O1`. The control omitted only the generated `zx_trace_check_range` call.
The portable comparison used two separately built runners, starting with the
one from the earlier view experiment. Times are median milliseconds through
process exit. Wins count pairs where the new time was lower.

| Workload | Executor | Checked reads | Batch proof | Wins |
| --- | --- | ---: | ---: | ---: |
| Mixed | Packaged C | 51.431 | 46.659 | 9/12 |
| Adler-32 | Packaged C | 24.732 | 21.536 | 11/12 |
| Mixed | Portable | 158.903 | 160.131 | 4/12 |
| Adler-32 | Portable | 67.779 | 67.961 | 6/12 |

Packaged medians fell by 9.3% and 12.9%. Portable medians rose by 0.8%
and 0.3%, so there is no demonstrated portable speedup from this step.
Neither workload measures Shovey.

An additional 17 results matched across Node, web, portable and packaged C.
The cases included empty and reversed ranges, exact batch boundaries,
fractional and negative indices, signed zero, NaN, infinity and reads past the
end. Inspection of the generated C confirmed that `a[i + 1]`, an increment
of two and a changing upper bound each prevented the proof.
