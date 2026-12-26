# Compiler speed evidence

Local observations from 25 December 2026 on a shared Ryzen 9 9950X host. These
measure compilation of existing example programs into ZX images, with an
already-built host compiler. They do not measure rebuilding the compiler.
The owner plan is `/home/wao/plans/ziran/Compiler speedup.md`.

## Original matrix

`measurements.jsonl` contains 66 clean, warm and comment-overlay observations;
`extra.jsonl` has 38 direct/control/semantic observations. `summary.json` records
binary identities, medians and limits. `verification.json` records inspected
images and executed baseline/changed console output. `final-controls.jsonl`
repeats six image hashes under the 2,444-file before/after manifest in
`source-manifest.json`. That final manifest does not retroactively prove the
entire earlier matrix ran against unchanged sources.

Clean means a new task-owned empty XDG derived-cache namespace, warm filesystem
pages and the existing checkout/SDK. Warm includes the namespace-populating first
sample. Edits use the real overlay protocol and fresh output images, without
physical source edits. No shared outputs/caches were deleted. Polling-quantized
pilot measurements and a wrapper-triggered compiler rebuild are excluded.

The original compiler was `4c14083e864fbb22008cd3c63668c1f384239955`, binary
`0f564c11673f732d45f3c5d37a37992b7fca96ba7d0944a552b5fe3658fb0918`.
Clean medians for TS, Python, Lua, TSX, React C and React Lua were respectively
60.79, 57.00, 225.35, 346.53, 361.08 and 825.49 ms. Warm behavior was similar.
The 10× goal remains open.

## P0 / P1a diagnostic captures

`p0-profiles.json` records the opt-in profiler milestone, compiler commit
`d82fa5b641ba5c13947a14e42a410178c409b36d`. `p1a-profiles.json` records raw
header-token reuse, including a stable 5,673-file before/after input manifest.
Each has seven alternating profiling-off/on pairs per case, after one discarded
warmup pair. Binary hashes are checked at both ends. Every P1a image matches its
P0 case hash. Profiled measurements are diagnostic only.

| Case | P0 off median ms | P1a off median ms | P1a header hits / misses |
| --- | ---: | ---: | ---: |
| hello-world/main.ts | 44.609 | 43.667 | 44 / 26 |
| lua-total/main.py | 44.039 | 46.936 | 44 / 26 |
| react/main.tsx | 376.068 | 339.128 | 260 / 52 |
| react/main.lua | 896.885 | 829.370 | 534 / 65 |

These are separate busy-host batches, not interleaved old/new binary controls.
The apparent larger-app improvement is modest; Python shows no win. Median
profiled preprocessing self time changes from 133.14 to 107.34 ms for TSX and
247.85 to 205.66 ms for Lua. P1a still expands macros and parses/lowers every
module, and does not retain work across processes. It cannot meet P1 or 10× alone.

## Reproduce

Use registered `desktop_run(project="/mnt/storage/Projects/ziran")`, serial
commands and the managed session's resource budgets. Build the current compiler
normally without cleaning shared artifacts. From the checkout:

```sh
make -j1 build/ziran-compile
python3 src/compiler/tools/test_compiler_profile.py
python3 src/compiler/tools/test_header_reuse.py
python3 tests/benchmarks/platform-runners/compiler-speed-analysis/measure-profile.py
```

The measurement harness writes a new P1a capture, checks prior P0 image hashes
and current source/binary stability, and cleans only its own temporary namespace.
Review whether current semantic source changes legitimately alter old images
before running it. The original matrix harnesses are preserved here as
`measure-original.py` and `measure-extra.py`; they are historical reproducer
inputs, not a claim that their old expected hashes match future revisions.

## Macro name index

Compiler [33e3d6f](https://git.waozi.xyz/ziran/ziran-compiler/commit/33e3d6f)
replaces the preprocessing macro list scan with a growing hash index. The
`macro-linear.json` control is the then-current 716b0a7 source with lookup counters
added; `macro-index.json` records the indexed implementation. Both contain seven
alternating off/on pairs after a discarded pair, with source/binary manifests.
All four image hashes and macro lookup counts match between implementations.

| Case | Linear off median / p95 ms | Index off median / p95 ms | Linear probes | Indexed probes |
| --- | ---: | ---: | ---: | ---: |
| hello-world/main.ts | 56.079 / 58.821 | 26.813 / 27.318 | 6,098,262 | 9,626 |
| lua-total/main.py | 56.454 / 80.145 | 29.331 / 34.841 | 6,098,262 | 9,626 |
| react/main.tsx | 455.739 / 507.631 | 267.415 / 292.712 | 33,977,804 | 83,534 |
| react/main.lua | 1018.629 / 1118.917 | 681.361 / 738.909 | 63,117,491 | 133,571 |

The p95 uses nearest rank (the maximum with seven observations). Captures are
separate busy-host groups; they do not establish a precise old/new speed ratio.
The comparison count reduction establishes removal of repeated linear work.
Profile-on comparisons increment counters per probe and therefore distort
linear timing more; only profile-off latencies above are scored.

One initial indexed capture was rejected because its whole-checkout input
manifest changed. The accepted indexed capture covers all compiler/example
sources, SDK configuration and all files of the dependency module directories
observed in the existing phase profiles: JavaScript, Lua, MUI and React.
There are no changed overlapping non-compiler inputs between the accepted
linear and indexed captures. This narrower dependency scope excludes unrelated
PDF, requests and spreadsheet work; the original linear manifest was broader.

Reproduce with `python3 tests/benchmarks/platform-runners/compiler-speed-analysis/measure-macros.py LABEL`.
It refuses to overwrite a capture and records/rejects input or binary drift.
The native C oracle stress test covers 1,400 names, table growth, 40 deliberate
collisions, head/interior/tail removal, redefinition, nested/recursive expansion
and last-good output preservation after a predefined-macro error. Header and
seven image/profiler checks, formatting, 27 neutral gate self-tests and the
archive ratchet passed locally (zero new, 300 existing policy observations).
Pushed, CI not checked yet. Persistent module reuse and 10× remain open.
