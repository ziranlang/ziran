# Native compilation with LLVM

Source builds apply shared optimizations before writing [ZX04](image.md). The native
backend reopens that image and emits LLVM IR. Clang generates machine code.
The portable executor remains available for downloaded images. The initial LLVM
measurements below used ZX03. See [ZX04 results](migration.md) for the
current image and execution profiles.

`ziran emit-native IMAGE.zx -o program.ll` replaces `zx2c`. The compiler also
accepts stdin and `--functions-only`. `ZIRAN_CLANG` selects the compiler for
standalone builds and Linux AOT packages. Android uses NDK Clang. Windows
uses Clang for the application object and MinGW GCC for the host and linker.

[Lowering](../../src/compiler/llvm.c) emits control flow, constants, register
copies, uncaptured locals and guarded numeric operations. The [fixed runtime](../../src/zx/compiled.c)
uses the same instruction definitions as the portable executor for dynamic
operations. Loop backedges can enter the existing checked trace machinery.
The native driver binds all linked functions by default. Only an explicit
selection profile can leave individual functions on the portable executor.
A compiled entry can still spend most of its time in runtime helpers.

## Native binary32 rounding

The shared C99 frontend emits the ZX `fround` builtin. The LLVM emitter
recognizes a single-argument call immediately after loading that builtin.
It emits `fptrunc` and `fpext` for numbers. Non-numeric values retain the
ordinary conversion and exception behavior. The emitter keeps a builtin
register that later instructions can still read. Debug scopes and jumps
into the call keep the ordinary call sequence.

On the [same ZX04 images](suites/llvm-round.json), the ray tracer median
fell from 152.254 to 123.856 ms over eight alternating pairs. Correlation
changed from 311.242 to 308.766 ms. The two programs entered 22 and 42
compiled bodies respectively, including C99 helpers, with zero interpreted
entries. The host is excluded. Both cases used the corrected adapter before
its DataView change. These timings isolate native rounding from the earlier
[frontend change](suites/wasm-memory.md).

## ZX04 helper operands

LLVM now retains only the operand words read by runtime helpers. The same
emitter handles packaged code and individual guest functions. A fused field
read keeps its operands together. Guard exits that share a source line reuse
one line entry. The portable image and native calling convention are unchanged.

In the [20-image comparison](suites/llvm-operands.json), the number of operand
words fell from 142,208 to 74,521. Total LLVM text fell from 12,182,885 to
11,694,710 bytes. After resolving all 19,225 helper references to their
argument values and removing the underlying arrays, both emitters produced
identical instructions. LLVM 19 assembled every candidate. The comparison
covers the ten cleverWASM core fixtures, Lua, typed examples and backend probes.

On Linux x86-64 the Shovey rules library shrank from 707,080 to 625,160
bytes. The Lua edge-case library shrank from 93,048 to 88,952 bytes. Both
preserved their per-function execution counts, all 176 final boards and the
Lua 5.1 reference output for the respective workloads. The Linux guest check
also passed replacement and suspension with the new emitter. These are size
and correctness measurements. Compile and execution time remain separate.

## Linux measurements

[Samples, image hashes and phase results](llvm-samples.json) cover a development
checkout on a Ryzen 9 9950X with concurrent SDK edits. These measurements
are evidence for the migration, not a release benchmark. Timings below are
medians in milliseconds, with lower values better.

The first LLVM version with shared loop batches ran seven alternating pairs
against stock LÖVE 11.5 with LuaJIT. All checkpoints and all 176 final board
encodings matched. A separate rendered replay counted 463,748 compiled root
runtime entries and zero interpreted entries. That count excludes host code
and does not give a CPU breakdown by itself.

| Shovey 0.6.180 | ZX with LLVM | LÖVE |
| --- | ---: | ---: |
| Launch through exit | 1,316.784 | 2,908.212 |
| Measured move save writes per run | 12.890 | 1,035.775 |
| Launch through exit less measured writes | 1,293.841 | 1,872.437 |
| Campaign replay | 1,106.702 | 402.151 |
| Setup in separate phase replay | 125.010 | 18.717 |
| Actions in separate phase replay | 584.298 | 53.555 |
| Encoding in separate phase replay | 138.771 | 14.432 |

The rendered run met the 2× target at 2.21×. Subtracting the sum of measured
writes within each run before taking medians gives 1.45×. This subtraction
estimates sensitivity to storage delays. It cannot predict performance on
another disk. The phase replay independently checked the same 176 rows on
every run. Actions accounted for the largest absolute gap at 531 ms.

## Follow-up lowering

The next revision compiled uncaptured local reads and writes and guarded Lua
arithmetic and comparisons directly. The isolated tests pinned both executors
to CPU 31, discarded one warm-up and alternated order over seven timed rounds.
In the samples, `v2` is the loop-batch version and `v3` includes this revision.
Each pair used the same image and matched output byte for byte.

| Workload | Portable | LLVM v2 | LLVM v3 |
| --- | ---: | ---: | ---: |
| Numeric | 129.289 | 82.265 | 82.642 |
| Effects | 163.986 | 137.448 | 136.042 |
| Isolated Shovey campaign | 1,159.746 | — | 934.262 |

The numeric profile reached all seven app bodies. Effects reached seven app
bodies and 11 of 12 module bodies. Both profiles recorded zero interpreted
entries. The isolated campaign used `test_support` and `verifyCampaign` with
the packaged Lua provider. Its 176 output rows matched the full campaign
hash. It excludes the player and has no LÖVE participant. The full comparison
above predates this follow-up.

The [previous numeric result](inline.md) was 35.338 ms for the same image.
The [former isolated campaign result](move-checks.md) was 425.246 ms.
These are historical comparisons across builds. LLVM still trails both.
Prioritize action-loop costs, especially Lua call frames, repeated field
reads and scalar predicates. Profile the action loop independently of the
renderer. Verify callback mutation, debug hooks and collection before
specializing any operations. Repeat the paired player and campaign tests
after a measurable change in the isolated replay.
