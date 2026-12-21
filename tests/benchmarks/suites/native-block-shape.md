# Native boxed block compilation

Measurements from 21 December 2026. Preparation used one low-priority compiler child
at a time, with a six CPU second limit and a 1 GiB address-space limit.

## Reproduced expensive phase

Read-only inspection of the current Breeze 209 generated LLVM module found
12,012 functions and 130,849,751 bytes. Its boxed `fn_zx_770` initializer has
219,327 body lines, including a straight-line block of 219,280 lines. It has
8,082 typed-store calls, 3,852 memory calls and 3,851 string calls. Its existing
attributes are `noinline optnone`.

An isolated temporary extraction of that function, its operand constant,
declarations and value-copy helper reached ARM Instruction Selection and was
stopped by the six CPU second limit. Peak RSS was 256,652 KiB. This probe used
NDK 28.2.13676358 Clang, ARMv7 Android API 21, `-O2 -fPIC`, and pass diagnostics.
It did not attach to or alter the live build. Temporary inputs were deleted.

Large line counts alone do not identify the expensive function: an isolated
91,392-line typed body from the same output completed LLVM 19 O2 optimization
in 0.55 seconds and NDK ARMv7 O2 compilation in 1.50 seconds (76,424 KiB peak
RSS). This is diagnostic isolation, not a measurement of the complete link.

## Controlled block-shape experiment

Run `python3 tests/benchmarks/native-block-shape.py --units 512`.
The input repeats the native emitter's frame-store, value-copy and runtime-call
shape. The proposed shape uses helpers containing 128 repetitions each. All
compiles pass `-O2`; the first row also retains the existing emitter's per-body
`optnone` attribute as a baseline. The second row controls for removing that
attribute without changing the block shape.

| Shape | Compile wall seconds | DAG Combining 2 wall seconds | Checked host result |
| --- | ---: | ---: | ---: |
| Flat, existing attributes | 0.6343 | 0.4798 | 8404992 |
| Flat, full optimization | 0.7706 | 0.3038 | 8404992 |
| Bounded helpers, full optimization | 0.2400 | 0.0649 | 8404992 |

With `--units 2048`, both flat forms reached ARM Instruction Selection and
exceeded the six CPU second limit. The bounded form completed in 1.0903 wall
seconds and returned the checked result 134283264. These are single samples,
not medians. Host execution checks cover the generated test's observable
effects; launch timings are too small and noisy to establish runtime speed.

## Production emitter verification

Rebuilt the unchanged compiler at `c2b6c42`, measured the baseline, applied the
native-emitter change and rebuilt the same `build/ziran-compile` once. Ran
`native-initializers.py --entries 256 --rounds 3 --image build/native-initializer.zx`
for both versions, reusing the exact image. This is a mixed C data initializer
with strings and integers, followed by checked access through a native loop.
Both forms use full O2, without `optnone` or `optsize` in the representative IR.

| Measurement | Before | After |
| --- | ---: | ---: |
| ARMv7 O2 compile seconds, three runs | 5.2792, 7.0661, 5.7848 | 1.0822, 1.0249, 0.9950 |
| Compile median seconds | 5.7848 | 1.0249 |
| Largest block, LLVM lines | 15620 | 2098 |
| Native helpers | 0 | 8 |
| Object bytes | 111032 | 102060 |
| Child-process RSS high-water mark, KiB | 110704 | 100276 |
| Checked native output | 581504 | 581504 |
| Native launch median, five runs, milliseconds | 3.068 | 1.972 |

The compile median decreased 82.3%. RSS includes the preceding encode/emission
children; it is not an isolated per-compile peak. Launch measurements are short
and noisy and establish no general runtime speedup. Loop bodies remain in their
original function. The portable image is 30,088 bytes with SHA-256
`03646b2acca49849e2669245945d4ffe984e4c9d2e23ad9bf44b4a8e01fb9dff` in both runs.
The compiler executable hashes were `d622b2b6ba8237141b736c70d1c19dcf55929484080f2462a3bfdae0ffcf563f`
and `38a940da803e608430abb7a959398779419088e070c659f4e2a3a7eefa6e6a17`.
The focused compile used Debian Clang 19.1.7 and ARMv7 Android API 21.

Local verification passed native IR hygiene (including wasm32 and ARMv7
lowering), native register alias/outline/loop-exclusion checks, source and binary
typed imports with native output `42`, formatting, and the runtime-policy gate
self-tests and archive ratchet. The ratchet still reports 765 pre-existing
observations, zero new; runtime conformance remains incomplete.

## Implementation scope

The emitter outlines only long straight-line boxed regions outside
loops into bounded native helpers operating on the same frame. It clears SSA
references across helper boundaries, retains frame-content facts, keeps
branches and invocation scratch in the original function, and removes the
large-body `optnone`/`optsize` exceptions. It changes no portable image bytes.
Other owners' native codegen edits are preserved.

The compiler pin is coordinated by zx01-delivery. No release or device action
is part of this task. These focused results do not measure the complete Breeze
link, app latency, or every native workload.
