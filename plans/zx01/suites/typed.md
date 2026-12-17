# ZX01 typed execution on Linux

## Native lowering on fixed images

On 16 December 2026 the [typed harness](../../../tests/benchmarks/typed/README.md)
compared two builds of `src/compiler/llvm.c` on an AMD Ryzen 9 9950X. The
[source before](https://git.waozi.xyz/ziran/ziran/src/commit/42d17892dfbc73ea6abbe815a73691b782e2de18/src/compiler/llvm.c)
and [source after](https://git.waozi.xyz/ziran/ziran/src/commit/5c61658dedfc8b6730b229cc27fa660ba4d7a415/src/compiler/llvm.c)
were each linked to the same local compiler archive with SHA-256
`75a3e40bca91f8458a9147a677a65fc75a4573012939afdd6c04c383995b9a1b`.
The revision IDs identify the LLVM source only. The [samples and manifests](typed-frame.json)
record the exact executables. The compiler and six native program libraries
were the only artifacts with different hashes.

Each row shows the median of nine alternating launch-to-exit pairs on CPU 31.
The timing includes loading and output. Both builds passed all 148 output lines
in portable and AOT execution. The web runtime also matched the 146 non-host
lines in Node, including the Lua provider built for WebAssembly.

| AOT program | Before (ms) | After (ms) | After faster in |
| --- | ---: | ---: | ---: |
| C99 word and byte aliases | 29.361 | 24.316 | 9/9 |
| Lua calling the same C99 module | 26.930 | 23.142 | 8/9 |
| TypeScript numeric and byte loops | 46.862 | 46.726 | 5/9 |
| TypeScript callbacks, exceptions and C99 hex encoding | 71.359 | 64.530 | 9/9 |

The C99 program entered 24 compiled bodies. The Lua case entered one Lua body
and 13 C99 bodies. The callback case entered seven TypeScript app bodies, one
module wrapper and ten C99 module bodies. No interpreted entries were counted
in those profiles. The same images had no `i32` result instructions, so these
changes cannot establish the speed of newly emitted integer instructions.

The embedded test sent two commands to a TSX and C99 guest that had only its
`.zx` file. Both the portable and AOT hosts returned the expected checksums.
Host counters exclude the child. In the timing control the same portable host
loaded the same guest twice per pair. The 148.568 and 146.381 ms medians show
variation with identical artifacts. They give no evidence of a guest speedup.

## Separating array access from integer generation

Three more batches used nine pairs each. The Linux runner, provider libraries,
AOT helper and fixture sources had identical hashes in all four experiments.
The web checks used the runtime frozen with each image set. There are no web
timings. The [raw manifests](typed-combined.json) include module counters,
expected output hashes, program sizes and instruction counts.

- [Guarded access](typed-guarded.json) changes only the LLVM implementation
  from `5c61658de` to [c8046dd78](https://git.waozi.xyz/ziran/ziran/commit/c8046dd7852c98260c68f98984a65d91b37b162d).
  Both versions compile the same images from compiler `fefbc993e628`.
- [Integer generation](typed-flow.json) holds LLVM at `5c61658de` and changes
  the images from `fefbc993e628` to `3d8bcad0f07e`. These are local compiler
  SHA-256 prefixes. The latter build was supplied for the
  [word propagation change](https://git.waozi.xyz/ziran/ziran/commit/100761f3f32692ab5ef71ab7e3acef700543317a).
- [Combined](typed-combined.json) compares the original images on `42d17892d`
  with the new images on `c8046dd78`. It is a separate paired experiment.

Each cell gives the before and after medians in milliseconds. The first four
rows use AOT. For the last row only the guest image can change. The portable
host always comes from the control.

| Program | Guarded access | Integer generation | Combined |
| --- | ---: | ---: | ---: |
| C99 | 23.497 → 20.297 | 22.988 → 22.720 | 27.667 → 19.086 |
| Lua calling C99 | 21.573 → 17.603 | 22.163 → 21.524 | 26.896 → 17.669 |
| Numeric TypeScript | 46.502 → 46.605 | 46.902 → 46.474 | 46.305 → 45.721 |
| Callbacks and hex encoding | 64.950 → 60.116 | 64.377 → 66.337 | 70.003 → 58.786 |
| Portable embedded guest | 148.711 → 146.271 | 148.136 → 142.286 | 149.374 → 143.652 |

The combined C99, Lua and callback runs were faster in all nine pairs. Both
batches that swapped the guest image improved in nine of nine pairs. The
portable guest medians fell by 3.9% and 3.8%. These are Linux process timings
with no guest native library. They do not measure adaptive guest compilation.

**Regression and variability.** With integer generation alone, the callback
median rose 3.0% and seven of nine launches took longer. All 38 new `i32`
results were constants in `__zxv_decode_utf8` (function 8). Neither AOT
profile recorded an entry into that function. The unchanged portable numeric
fixture varied by 3.4% in this batch. The measured regression merits tracking,
but these data do not attribute it to slower integer execution.

**Where the integer operations appear.** The previous reader reopened all
three images containing the C99 scan. In each graph the C99 `scan` grew from
176 to 185 serialized instructions. It gained six `i32` constants and four
`i32` operations, one each of `mul`, `and`, `lshr` and `add`. The separate
TSX `scan` stayed at 56 instructions with no `i32` results. Whole-image counts
include setup code and library functions. Of 185 `i32` results in the C99 app,
167 were constants. The Lua and embedded guest images each had 179 `i32`
results. The earlier portable and AOT hosts both accepted the new guest and
returned `2732062745/2304819213` then `1773519024/2304819213` without a compiler
on the executable search path.
