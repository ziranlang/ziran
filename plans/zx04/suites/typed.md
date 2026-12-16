# ZX04 typed execution on Linux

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
