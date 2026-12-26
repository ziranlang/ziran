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

## Declaration lookup and integrated frontend baseline

Compiler commit [871fc47](https://git.waozi.xyz/ziran/ziran-compiler/commit/871fc47)
indexes large C99 lexical scopes while retaining declaration order and full name
comparisons. `names-linear.json` and `names-index.json` capture seven profiler-off
and seven profiler-on observations for each entry. Counts are parser-only:
TS/Python probes fall from 2,264,890 to 75,502, React TSX from 17,925,703 to
509,835, and React Lua from 32,248,131 to 960,100, with lookup counts unchanged.
Separate busy-host groups and instrumentation on the linear path preclude a
precise end-to-end speedup claim. `summarize-core.py names-linear names-index`
prints ordinary wall/CPU medians separately from diagnostic phase self times.
`core-baseline.json` is the preceding current-binary profiling control group.

`core-builds-precache.json` is the accepted full normal-CLI baseline after
871fc47 and sibling commits 139c53f/b822fee, before persistent preprocessing
snapshots. Its binary SHA-256 is
`9fcbe3d27bc95647f775488889c7339f1cf2a3a7044231bfeb6673a27ee0469e`.
The recorded 4,454 input files and executable remained stable throughout the
capture. The types coordinator's then-current changes are included in that
binary; this is a combined baseline, not an isolated assembly comparison.

| Entry | Clean median / p95 ms | Warm median / p95 ms | Semantic median / p95 ms |
| --- | ---: | ---: | ---: |
| react/main.tsx | 153.301 / 223.417 | 144.141 / 169.641 | 146.184 / 510.521 |
| mui/main.tsx | 53.923 / 81.029 | 54.371 / 73.405 | 52.622 / 73.098 |
| MaterialGallery/main.tsx | 98.479 / 132.988 | 82.819 / 118.511 | 90.092 / 145.783 |

Reproduce with `python3 tests/benchmarks/platform-runners/compiler-speed-analysis/measure-builds.py LABEL`.
The harness runs serially through the ordinary `./ziran build` entry, seven
observations per case/mode in rotating order. Clean uses a new private cache
namespace; warm uses an already populated namespace. Semantic edits use the
real overlay protocol and change color/text content. Every command publishes
a fresh output that is inspected outside the timed interval. Unchanged hashes
must match; semantic hashes must differ. No shared cache/output is deleted,
and kernel page cache is not flushed. Diagnostic warmups/profiles are stored
separately from scored rows. Nearest-rank p95 with seven observations is the
largest observation. Individual-child CPU/RSS is retained, not aggregate
cgroup peak. Some pilot captures were rejected while fixing harness parsing
of package-link stderr and an absent optional root lockfile; they are excluded.

The original React TSX clean/warm/semantic 10× limits of 34.65/35.13/38.62 ms
remain unmet. These changes are pushed, CI not checked yet; full compiler,
UI and device verification are not implied by these targeted captures.
