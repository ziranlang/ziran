# Assemblium browser benchmarks

Run from the Ziran root on Linux x86-64 with Python 3.10+, NASM, Clang,
GNU `size`, the SDK build dependencies and access to raw.githubusercontent.com.

```sh
python3 tests/benchmarks/assemblium/run.py
```

Use `--baseline` to run only the NASM and saved-image native comparison.
The full run also exports each `.zx` with `./ziran build IMAGE.zx --target asm -o OUTPUT.s`,
reassembles it with `clang -c` and links the object with the same runtime and
host providers. Both checks run on that executable too. Temporary inputs and outputs are removed.

Use `--case` to select a routine. Repeat it to select several. The default
runs all 23. Add `--check-only` to verify every output without timing.
For example, compare the original layout predictor and opacity blend without the hybrid decoder’s Linux-specific host bindings.

```sh
python3 tests/benchmarks/assemblium/run.py --case paeth --case opacity
```

| Case | Original routine | Checked inputs |
| --- | --- | --- |
| `tab-width` | `chrome_tab_width` | Widths 0–4,095 with tab counts −1 through 14 |
| `round-inset` | `_fb_round_inset` | All 128 rows at corner radii 0–63 |
| `floor` | `_ttf_floor` | 4,096 signed sixteenth-pixel positions from −128 to 127.9375 |
| `ceil` | `_ttf_ceil` | Same positions, including exact integers |
| `css` | `hex_nibble` | All 256 bytes |
| `base64` | `_b64_val` | All 256 bytes |
| `framebuffer` | `_fb_byte_to_cp` | All 256 bytes |
| `png` | `_png_bitrev` | All 512 nine-bit values at widths 5, 7, 8 and 9 |
| `paeth` | `lay_paeth` | 4,096 triples on a 0–255 grid with step 17 |
| `opacity` | `lay_blend_opacity` | All 65,536 alpha/opacity pairs with RGB `0x123456` |
| `median` | `h264_median3` | 32,768 signed triples from −9 to 270 with step 9 |
| `min-ref` | `h264_min_pos_ref` | Same triples, including invalid reference indices |
| `vp8` | `vp8_clamp_qidx` | Every integer from −256 through 255 |
| `regex` | `re_decode_esc_char` | All 256 bytes |
| `ulaw` | `g711_ulaw_to_s16` | All 256 µ-law codes |
| `alaw` | `g711_alaw_to_s16` | All 256 A-law codes |
| `ident-start` | `is_ident_start` | All 256 bytes |
| `ident-char` | `is_ident_char` with `is_ident_start` | All 256 bytes |
| `ttf-byte` | `_ttf_map_byte` | All 256 bytes |
| `ttf-size` | `_ttf_clamp_px` | Every integer from −256 through 255 |
| `rtl` | `_ttf_is_rtl` | All 65,536 16-bit values |
| `neutral` | `_ttf_is_bidi_neutral` | All 65,536 16-bit values |
| `vp8-encode` | `vp8e_clamp_u8` | Every integer from −512 through 511 |

The scalar Paeth case measures the upstream layout routine unchanged.
The full PNG test below separately measures scanline reconstruction.

The script streams [pinned Assemblium sources](https://github.com/abedelez/assemblium/tree/67c98aa08a0b9a313a447895b96bc55201c1e301/src)
and checks each complete file against `sources.py` before using a routine.
NASM and Ziran read the same `.asm` file, including the original routine,
character literals, semicolon comments and local labels. The script deletes
the source before building native code and exporting the assembly listing
from the saved `.zx` image.

Untimed programs check all 32 result bits against Python for each listed input.
The timed callers fold all returns into a 32-bit checksum. A sentinel above
the sum lets four output bytes share one call site. This reduced the CSS
caller plus decoder from 135 to 121 NASM bytes and 3,829 to 3,643 ZX native
bytes locally. The decoder itself is unchanged.

After one warm-up, 11 paired rounds rotate executable order and alternate
short and long runs. Each executable must emit the correct checksum and exit
successfully every time. The first two medians cover launch to exit for
4,194,304 and 33,554,432 calls. For G.711, complete sweeps at these counts
produce zero for both checksums. The short and long audio runs therefore
include 17 and 31 extra calls respectively, with both partial sweeps checked.
The median paired difference divided by the
additional calls estimates ns/call including loop and checksum work, cancelling
constant process overhead. System load and differences in code layout can
still affect this estimate.

Sizes sum `.text` and `.text.*` in bytes. Compare `original.o` with `app.o`
for code before host linking, including the caller and any generated helpers.
`measure-cc` records the SDK object’s sections at link time and invokes
`CC` (default `cc`) once per object with identical host inputs. The `nasm` and `native` executable sizes
include startup and linked runtime code. `output.o` measures the Clang
reassembly separately.

## Division and scalar floating-point checks

```sh
python3 tests/benchmarks/assemblium/run.py --case tab-width --case round-inset --case floor --case ceil
```

These four routines exercise unsigned division, scalar integer conversions,
square root and floating-point comparisons. Python computes corner spans
with integer square root and checks both rounding directions independently.
`probe.py` is the shorter compile-only check for the same four routines.

## Earlier CSS measurements on Linux x86-64 (unrolled output)

The saved Assemblium workload exposed two branches for a single `jbe`.
Comparing the original operands for equality and combining carry and zero as
bits lets LLVM emit one range comparison. The listing dropped from 51 to 35
`cmp` instructions across its generated functions. Application `.text` fell
from 3,845 to 3,829 bytes. The original NASM object used 135 bytes. The ZX
object also contains generated function entry points and runtime helpers.

In an interleaved run of the same input with 11 samples per executable,
NASM took 6.451 ms, the original ZX native build took 6.610 ms and the
[optimized build](https://git.waozi.xyz/ziran/asm/commit/f35bd890605105da0a78b7415eae222c36ed6f84)
took 5.471 ms. That is a 17.2% reduction in median time for this workload.

A separate full run measured 6.863 ms for NASM, 5.785 ms for ZX native and
6.290 ms for the reassembled listing. Both ZX objects had 3,829 bytes of
executable sections. All three executables matched the 256 byte results and
returned checksum `3d8e4000` for 4,194,304 calls. These short process timings
vary with system load and do not measure the whole browser.

## Whole browser operations

```sh
python3 tests/benchmarks/assemblium/browser.py
```

For a direct run of only the original assembly, use the following command.
It assembles the unmodified browser modules with NASM and links the C timing
host with Clang. It skips ZX compilation, runtime linking and assembly export.
It still checks all three output digests and reports 11-round medians.

```sh
python3 tests/benchmarks/assemblium/browser.py --nasm-only
```

The full comparison rotates `nasm direct` through the same rounds as the ZX
executables. `native` runs the compiler's object. `reassembled` runs the
exported `.s` assembled by `clang -c` and linked with the same host inputs.
Each ZX executable supports the same byte I/O modes and PNG-specific pixel modes.

- `console` uses the SDK stream functions and standard input pushback.
- `memory` binds `__c_getchar_direct` and `__c_putchar_direct` to bounded
  in-process byte I/O in the benchmark host. It requires both bindings,
  checks input consumption and captures the same output bytes. The generated
  assembly and all browser calculations stay unchanged. The reported I/O
  speedup is the median of paired console-time/memory-time ratios.
- `bytes` passes the same byte stream through the checked i32 bridge in
  `typed.asm`. It preserves every call, byte boundary and ZX instruction of
  `memory` while avoiding argument boxing. HTML, CSS, PNG byte calls and PNG
  scanlines all exercise this path. The host rejects calls through the boxed
  bindings in this mode. The report compares paired times with `memory` and
  direct NASM.
- `entry` feeds the same checked bytes as `bytes` and calls the generated
  typed `__c_main` after the first warmup block initializes the runtime. The
  harness checks the saved image's function index, exported symbol, signature,
  return status and stack balance. This measures a host linked to one known
  image. Dynamic `zx_call` overhead remains visible in the `bytes` results.
- `word` measures the same scalar calls as `entry` with one i32 input and a
  direct i32 result. The low byte selects a tag, hex or Paeth calculation.
  The remaining bytes carry the operands. No result is cached. The first
  untimed call still initializes the image through its byte entry. Before
  timing either executable, the host checks all 256 tag and hex bytes against
  the byte path and all 16,777,216 Paeth triples against a separate predictor.
  The paired speedup compares `word` with `entry` at identical call counts.
- `word-select` uses the same packed operands and one ZX entry per PNG byte.
  It runs the selection logic from `fused` for one channel at a time. The
  ordinary `word` path retains the extracted NASM branches. Both paths are
  checked exhaustively, then compared over 31,744 calls per decode. This
  separates the effect of the predictor from the effect of batching rows.
- `pixels` binds those same two i32 slots to a benchmark-specific RGBA
  transport. This mode requires the memory host and runs only on PNG rows.

The Linux host builds the pinned browser’s HTML, CSS, PNG, inflate, memory,
utility and syscall modules directly from verified streams using anonymous
memory files. No source tree or installed browser is needed. The three builds
use the same repository inputs, pinned by SHA-256 in `browser.py`.

| Timed operation | Input | Block executed in ZX in the two hybrid builds |
| --- | --- | --- |
| `html_parse` including tokenization and DOM construction | `tests/ui/page_look.html` | Known void-tag comparisons in `is_void_tag` |
| `css_parse_external_sheet` and `css_apply_document` on a freshly parsed page | `tests/native-inline-flow/view.css` | `hex_nibble` for CSS colors |
| `png_decode` including inflate and scanline reconstruction | `examples/account-forms/flower.png` | Paeth predictor selection for filter 4 |

The reference uses upstream NASM throughout. The other two keep memory access,
SIMD, system calls and the rest of the browser in NASM. The System V bridge
passes live operands to one saved ZX image using the selected transport.
The per-byte PNG bridge saves the stride in `rcx` and the byte offset in `rdx`.
The pinned loop reloads all three predictor inputs before each call and consumes
the result in `r11d`. HTML and CSS retain their private calling conventions.
Both the native object and the Clang reassembly run inside the SDK host.
Per-block timings include register preservation, transport and ZX entry.
The PNG comparison measures this cost at two different call frequencies.
These timings cover hybrid workloads, with only the listed blocks in ZX.

The host times 100 HTML or CSS operations or 11 PNG decodes after one
warm-up per process. Input reads, host startup, CSS document preparation,
output serialization and pixel release are outside the clock. Eleven measured
rounds rotate process order after a warm-up round. All timed processes run on
the lowest CPU in the allowed affinity set. Each process returns its
last document’s node links, text, attributes, selected style fields and rule
contents, or the complete 128 × 128 pixel buffer. The harness checks the
reference digest, compares bytes across all runs and requires consistent,
nonzero calls to the relevant ZX block. Reported times are medians of the
per-process averages.

For each hybrid executable and I/O mode the harness also reports the median of the eleven
paired differences from NASM, divided by the number of ZX calls per operation.
This includes changes in the code being timed, register saves, ZX entry and
byte I/O. Small differences can change sign with system load. In an earlier console-only Linux x86-64
run the harness verified all 65,536 pixel bytes and measured 31,744 calls per PNG.
The median decode took 549 µs with NASM, 13,263 µs with the ZX native block
and 13,302 µs with the reassembled block. The paired differences were +399
and +388 ns per call. Crossing once per byte dominated this test even though
individual scalar loops ran competitively when kept inside ZX.


### PNG scanline comparison

`browser.py` rotates both PNG modes through the same rounds with a shared
NASM reference. The native and reassembled binaries each contain both modes.
`png` crosses into ZX for every Paeth byte. `png-row` enters once per
Paeth scanline and reconstructs all 512 bytes inside ZX. Two 32-bit registers
retain the previous four reconstructed bytes and the previous four bytes from
the row above. This supplies the left and upper-left values to the same
extracted predictor without extra console reads. The host rejects input that
does not match the pinned image’s four-byte pixel stride and row length.

The harness requires 31,744 byte calls or 62 row calls per image and checks
both modes against the same NASM pixel buffer. It reports the median of the
11 within-round byte-time/row-time ratios for each executable. These ratios
cover the complete decode, including inflate and all other filters. The
per-block difference from NASM has a different denominator in each mode.


### Packed PNG pixels

```sh
python3 tests/benchmarks/assemblium/browser.py --png-only
```

`png-row pixels` reads a filtered RGBA pixel and the pixel above it directly
from the decoder buffers. ZX applies the upstream Paeth block independently
to the four channels in an unrolled loop and returns one reconstructed pixel
in place. The host
checks the read/write order and bounds. The packed loop exchanges 384 data
words per row instead of 1,536 individual bytes, plus one selector in both
modes. All 62 Paeth rows still enter ZX. The remaining filters, inflate and
pixel conversion run in the original assembly.

The reported pixel speedup is the median of paired whole-decode times for
`png-row memory` divided by `png-row pixels`. Every timed decode must match
its warm-up buffer byte for byte outside the timer. The final buffer must
also match direct NASM and the pinned digest. Add `--nasm-only` to measure
the original assembly alone.

### Typed I/O

`png-row typed` runs the same packed ZX loop and uses the same checked pixel
buffers as `png-row pixels`. The Linux x86-64 benchmark host links `typed.asm`
to pass the two i32 stream calls directly to the pixel reader and writer.
The same bridge carries the byte stream in `bytes` mode. Both uses avoid
building runtime frames and boxing each word. The host checks the
slot names, arities and i32 signatures at startup and rejects boxed calls in
this mode. Other calls retain the normal runtime dispatch. The direct NASM
executable has no ZX host or dispatch wrapper.

For both packed modes, `x NASM time` is the median of 11 paired ratios of
full decode time to direct NASM time. The target is at most 1.30× for each
`typed` executable. Timing depends on machine load, so the script reports the
ratio and treats output and call-count mismatches as errors.

### Fused PNG scanline loop

`png-row fused` keeps the `typed` path as a same-run baseline. The new ZX
loop uses conditional moves to select the Paeth predictor. For left `a`,
above `b` and upper-left `c`, it compares `3*c - a - b` with the smaller
and larger of `a` and `b`. At or below the lower threshold it selects the
larger endpoint, at or above the upper threshold it selects the smaller,
and between them it selects `c`. This preserves PNG tie ordering.

Each write also returns the next residual when one remains. A 128-pixel
row now takes 258 host calls including the selector, down from 385. All
prediction and reconstruction still run in ZX. Before timing, the harness
runs all 256³ neighbor triples through each compiled fused loop and checks
the reconstructed bytes against the distance-based Paeth rule. The reported
speedup over `typed` is the median of paired full-decode time ratios.

`png-row fused-entry` calls the same fused body through its typed entry after
one normal warmup call initializes the module. It checks the entry signature,
return status, restored ZX stack and every scanline boundary. The driver runs
all 256³ Paeth triples through both entry paths and checks the pinned PNG and
all 62 row calls on every decode. Its paired ratio against `fused` isolates
the cost of entering the same saved image for each row.

### Four-channel PNG prediction

`png-row lanes` uses the same entry point, row count and pixel transport as
`fused-entry`. Instead of running the predictor four times in succession,
ZX widens each RGBA pixel into four 16-bit lanes in one 64-bit register. The
left and upper-left pixels stay widened across iterations. Each comparison
adds a bias of 32,768 to the minuend. All differences lie between −765 and
765, so no carry or borrow crosses a lane. The high bits of the results
select the predictors. After adding the residual, ZX masks each lane to
eight bits and repacks the pixel.

Before timing, the driver checks all 16,777,216 combinations of left, above
and upper-left in **each** channel of both compiled outputs. Permuting the
neighbors between adjacent channels tests lane isolation. The reference
continues to use absolute distances. The reported speedup compares paired
whole-decode times with `fused-entry`. The original NASM decoder and the
other hybrid modes stay in the same run.
