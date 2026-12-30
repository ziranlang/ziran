# Compiler speed evidence

Local observations from 25–26 December 2026 on a shared Ryzen 9 9950X host. These
measure compilation of existing example programs into ZX images, with an
already-built host compiler. They do not measure rebuilding the compiler.
The owner plan is `/home/wao/plans/ziran/Compiler speedup.md`.

## Latest evidence

[Caching property declarations](held-property.md) skipped 88,336 lookups on Breeze and none on Practice. Rejected after Practice slowed by 9.65%.

[Resolved name reads](held-reads.md) cut replay block requests by 21.1% on Breeze and 20.1% on Practice. Cold medians changed by −4.95% and +0.78% respectively. Median process peak RSS rose slightly on both.

[Held-type propagation](held-lazy.md) eliminated 23,512 type allocations on Breeze and 9,125 on Practice. Earlier [compact type records](type-layout.md) reduced aligned type size to 208 bytes. These cold comparisons use separate inputs. Timing remains inconclusive.

The owner now prioritizes lower real compiler peak memory while improving speed; 1.5× full fresh compilation is sufficient and is not yet achieved. Counter controls have not established real-app RSS savings. The older 2×/10× budgets below and in retained reports are historical; current fixed large-app 1.5× caps are Breeze 1691.971 ms and Practice 679.836 ms. [Language results](language-results.md) give the fixed nine-input clean/warm/edit matrix, CPU, memory and budgets. [Counter columns](counter-results.md) retain a phase and sparse-memory improvement with mixed full-build timings. [Liveness worklist](liveness-results.md) was rejected after real app controls. [Compiler and libc attribution](library-attribution.md) resolves sampled library offsets with exact-build-ID debug data. [GDB caller paths](gdb-callgraph.md) add 209 complete samples with matched direct/sampled app images and exact libc names. These profiles are diagnostic evidence rather than speedup results.

[Memory attribution](memory.md) adds validated real-app arena censuses: Breeze 463.868 MiB and Practice 247.515 MiB used frontend storage at release, with exact direct/debugger images. This identifies retained storage; it is not a memory reduction or speedup result.

[Allocation callers](allocation.md) attribute 93.645%/95.001% of retained frontend bytes with private links that preserve exact app images. This attribution itself establishes no improvement. The subsequent [C99 string joining change](strings.md) removes repeated prefix copies: seven matched app pairs show median peak RSS reductions of 6.97% in Breeze and 12.33% in Practice with exact output images. Median time changes are modest and Breeze tail latency worsens; whole-build 1.5× remains unproven.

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

Use registered `desktop_run(project="/mnt/storage/Projects/ziran/ziran")`, serial
commands and the managed session's resource budgets. Build the current compiler
normally without cleaning shared artifacts. From the checkout:

```sh
make -j1 build/ziran-compile
python3 src/compiler/tests/test_compiler_profile.py
python3 src/compiler/frontends/c99/tests/sdk/test_header_reuse.py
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


## Rejected persistent C99 cache experiments and guarded includes

The owner plan records the full decision and local receipts. Three measured
persistent designs were rejected and removed from the active compiler: expanded
tokens (`preprocess-v1.json`), packed tokens (`preprocess-v2.json`), and parsed
syntax graphs (`syntax-v3.json`). Each accepted capture contains 126 alternating
cache=0/1 application builds and 18 separate profiles with stable compiler/input
hashes. Output bytes match between controls; semantic edits differ. All use
fresh output files and private cache namespaces. These are version-separated
experiments; do not interpret their rows as one continuous controlled speedup.

| React TSX | Clean off/on ms | Warm off/on ms | Edit off/on ms |
| --- | ---: | ---: | ---: |
| Expanded tokens | 80.969 / 135.862 | 80.832 / 92.031 | 75.564 / 90.350 |
| Packed tokens | 73.015 / 101.046 | 76.493 / 71.704 | 79.042 / 80.081 |
| Parsed syntax | 64.902 / 107.956 | 58.897 / 57.638 | 59.685 / 57.908 |

The AST warm cache validates/reconstructs 247,406 objects from 26.664 MB for
React TSX. Separate warm profiles measured 21.06 ms preprocessing/validation and
12.60 ms reconstruction, versus 18.88 ms preprocessing and 13.77 ms parsing
without the cache. MUI and Gallery also regress on clean builds and have mixed
warm results. No persistent C99 cache is shipped. The source of the final
rejected design is retained as `syntax-v3-experiment.patch`, relative to compiler
base d224e3a (also applies before the header-guard change on 614210d); its records
bind layout to the loaded compiler identity. `measure-preprocess.py` is a
historical harness for that experiment and requires the experimental compiler.
Earlier token formats are recorded measurements, not separately retained source.

[Compiler c0611a2](https://git.waozi.xyz/ziran/ziran-compiler/commit/c0611a2)
adds a smaller include-guard optimization. `header-guards.json` contains 210
alternating ordinary CLI clean/warm/semantic observations plus 30 unscored
profiles, controlled with `ZIRAN_C99_HEADER_GUARDS=0/1` on the same binary. Every
image is inspected and output hashes agree. Inputs and binary stayed stable.
Application timings are mixed; no broad speedup factor is claimed. React TSX
skips 47 inactive bodies / 23,361 raw tokens after resolving and reading current
header bytes. Headers with outer alternatives or trailing content use the full
directive walk, and undef allows re-entry.

`header-guard-repeat.json` measures a synthetic header with 512 declarations
included 256 times: 32 alternating direct-compiler pairs, after one unscored pair.
Median CPU is 19.5055 / 16.853 ms, wall 20.3025 / 18.1294 ms off/on; paired median
CPU saving is 1.6905 ms (25/32 wins). All hashes agree and the resulting image
passes inspection/execution. This stress case is not an application speedup.
Reproduce using `measure-header-guards.py LABEL` or `measure-guard-repeat.py`.

Local checks passed: native-C/differential header semantics, overlays and shadows,
macro and name collisions/diagnostics, seven profiler/image cases, 27 policy gate
self-tests, portable math checks and current archive ratchet with zero new / 300
existing observations. Runtime neutrality remains incomplete. No full compiler
suite, CI, UI pixels, release or device install is implied.

## Source language CLI builds

[Full results](language-results.md) include CPU, RSS, phases, module costs and the updated 2× comparison budgets. Audit the retained evidence with `python3 -B tests/benchmarks/platform-runners/compiler-speed-analysis/language-review.py`.

`languages-final.json` records the fixed nine-case baseline on compiler `c0611a2`
with the default C99 header guard optimization. `languages.json` preserves the
previous capture. All 198 new images matched the earlier SHA-256 values for
their respective inputs. Run from the SDK root with the compiler built and a
fresh output path.

```sh
d=tests/benchmarks/platform-runners/compiler-speed-analysis
python3 "$d/measure-languages.py" "$d/languages-repeat.json"
```

Each cell shows median / nearest-rank p95 wall milliseconds over seven CLI
builds. With seven trials p95 is the maximum. The 10× column is a goal equal
to one tenth of this clean median. No case reached that goal.

| Entry | Clean | Warm | Semantic edit | 10× target (ms) |
|---|---:|---:|---:|---:|
| C99 | 19.66 / 28.33 | 16.45 / 23.85 | 17.48 / 22.93 | 1.966 |
| Java | 22.83 / 35.85 | 19.12 / 37.04 | 16.79 / 26.99 | 2.283 |
| JavaScript | 12.83 / 73.06 | 13.64 / 34.04 | 14.86 / 29.74 | 1.283 |
| Lua | 53.09 / 81.64 | 56.83 / 93.58 | 56.53 / 101.03 | 5.309 |
| Python | 166.93 / 228.50 | 158.73 / 201.29 | 162.09 / 231.61 | 16.693 |
| TypeScript | 15.23 / 23.58 | 15.79 / 21.10 | 14.59 / 23.59 | 1.523 |
| JSX | 15.30 / 16.63 | 15.27 / 19.10 | 15.97 / 19.14 | 1.530 |
| TSX | 17.45 / 26.55 | 16.71 / 35.69 | 16.53 / 31.45 | 1.745 |
| HTML | 17.27 / 24.19 | 17.20 / 32.90 | 21.40 / 22.58 | 1.727 |

The first six cases run the same 32-step calculation. JSX and TSX exercise
markup syntax and HTML exercises markup lowering. Each trial starts with an
empty XDG cache, builds unchanged, then changes the seed or 32 labels at the
same path. OS file caches stay warm. `wait4` reports user plus system CPU for
the command and the largest child peak RSS. The summaries use medians.
Every image passed inspection. Both versions of each console case ran on ZX
and native. The markup checks read labels from the image, without rendering.

Each `cases[ext].profile.report` holds one separate unscored compiler profile.
Sum `self_ns` across modules by phase and add `unscoped_ns` to recover
`elapsed_ns`. Inclusive times overlap. The timed rows exclude profiling.
`$SCRATCH` denotes the removed temporary directory. Input hashes and the
compiler revision identify the capture independently of the SDK gitlink.


## GPU cost-floor attempt

`gpu-transfer-floor.c` and `measure-gpu-floor.py` attempt headless fresh-process
AMD Vulkan setup and validated 256 KiB / 4 MiB / 16 MiB round trips. There is no
shader/pipeline or compiler GPU work; successful numbers would be a cost floor.
The actual attempt failed at `vkEnumeratePhysicalDevices` (-3), recorded in
`gpu-transfer-floor.failed.json`. Installed RADV reports Permission denied opening
both render nodes. Hardware inventory identifies AMD1002:67df and1002:13c0, with
no NVIDIA device/nvcc/nvidia-smi. No GPU timings or CUDA speedup are claimed and
no alternate provider, permission change or driver install was used. The native
probe builds; hardware execution did not pass in the managed environment.

## Encoder comparison on 26 December 2026

Practice and Python compiled faster in this capture. The other four cases
had higher median wall times. The scalar control already accounts for most
of the improvement. SSE2 reduced the measured type-flow phase in all six
cases, but its incremental effect on total build time varied.

| Source | Full sweeps, ms | Active rounds, scalar, ms | Active rounds, SSE2, ms | Full → SSE2 |
| --- | ---: | ---: | ---: | ---: |
| Practice | 1129.859 | 894.662 | 885.469 | −21.6% |
| Python | 185.037 | 143.421 | 144.427 | −21.9% |
| Lua | 46.186 | 44.436 | 47.299 | +2.4% |
| React | 61.390 | 69.115 | 65.161 | +6.1% |
| Material Gallery | 68.352 | 72.074 | 69.380 | +1.5% |
| MUI | 30.802 | 31.054 | 31.968 | +3.8% |

Each cell is the median of seven unprofiled fresh Linux processes on a
shared host, rotating and reversing arm order. Three separate profiles per
arm give inclusive phase times. Practice counter analysis went from 203.242
to 47.577 ms and Python from 47.308 to 7.303 ms. Scalar to SSE2 type-flow
medians were 23.294 to 17.881 ms and 6.968 to 3.001 ms respectively. Nested
phase times overlap. The small sample and concurrent work limit claims about
small differences. These measurements cover direct source-to-ZX compilation,
including module bodies. They exclude the shell launcher, compiler rebuild,
package installation, image inspection, native host linking and app launch.

`encode-measure.py` uses `build/ziran-compile build ENTRY --target zx -o OUTPUT`
with fresh XDG and output directories, warm OS pages and no earlier compiler
output. Large apps install locked dependencies before each timing, with
prepared external C includes available as in `measure-cold.py`. Python and
Lua use the original inputs in `languages-final.json`. Every accepted image
passed inspection and had identical size and SHA-256 across all 30 builds
of its case. Source hashes bracket each group. The binary is checked before
and after every build. Profiled trials additionally compare module hashes,
including adjacent module headers. These lists describe observed inputs and
selected source trees, not a trace of every file read by the operating system.

- `encode-rows.jsonl` stores wall nanoseconds, user and system seconds, peak
  RSS in KiB and image identities. `encode-profiles.jsonl.gz` contains full
  reports keyed by case, attempt, trial, arm and profiling flag. Temporary
  paths use `$SCRATCH` and `$TRIAL`. `encode-manifest.json` records the
  diagnostic binary, source hashes, app revisions and accepted attempts.
- `encode-control.patch` is the exact temporary patch for this recapture
  against compiler `b5b69a0d79bea898412c06f9fcd861c9cb8a3cba`. Apply it in
  `src/compiler` during an exclusive rebuild window. Build once with
  `make -j1 build/ziran-compile` from the SDK root. Run `encode-measure.py`
  with the recorded output files moved aside. Reverse only that patch and
  rebuild immediately after collection, including on failure. The harness
  opens the row and profile files exclusively. Keep the original evidence.
- Control marker 1 enables full sweeps and scalar joins, emulating the
  pre-`8c75be2` work within the new solver. It retains active bookkeeping
  and the fixed entry treatment. Marker 2 enables changed-block rounds,
  first-edge `memcpy` and scalar joins. Marker 3 keeps those changes and uses
  SSE2 for subsequent joins. The first contrast combines two changes. The
  second isolates the vector merge. Only the diagnostic build has switches.
- Run `python3 encode-review.py` in this directory to check the rows, profile
  accounting and arm markers, then print time and memory medians. Run
  `python3 encode-differential.py` on x86-64 Linux against production sources.
  It streams the original solver from compiler `22dd0fa` and uses the same
  transfer functions for both solvers. Both scalar and SSE2 tests passed
  65,536 state pairs and 12,000 generated graphs each. The graphs compare
  per-instruction proofs. The application runs compare the complete image.

### Exclusions and provenance

No Breeze speedup is claimed. The first attempt stopped on a changed image
while React sources were changing. `encode-rejected-rows.jsonl` and
`encode-rejected-profiles.jsonl.gz` retain the preceding 22 rows and 21
profiles from that attempt, all excluded. The mismatching build stopped
before its row was saved. The grouped run stopped during Breeze after two
profiles when another rebuild changed the compiler hash from `b969fb76` to
`a07d6ad7`. Those two rows remain in the main files and are excluded. The
six earlier completed cases passed their checks before that replacement.
The frozen Lua frontend source hash begins `c55f4c96`. The subsequent local
edit began `bd0e9b72`. Production was rebuilt without the diagnostic patch
with SHA-256 `9f3305b6752e7a5604e773a03aea45c6a1ca149a8dc9d7ca0866d3352ebc5780`.

`encode-historical.json` contains receipt-only observations from the earlier
experiment. Its temporary control, raw trials and complete profiles were not
retained. The original medians and hashes are separate from this recapture.
No raw samples were inferred. The 74 input keys include three example paths
recorded both as relative and absolute names. The anomalous 1715.88 ms Python
wall median belongs to a different binary and is excluded from comparisons.

## Large-app interrupted-PC diagnostics

`sample-hotspots.py` and `sample-hotspots.c` collect actual Linux/x86-64 CPU interrupted instruction pointers from fresh direct compiler builds. The separate shared helper requests a 1 ms ITIMER_PROF interval; the observed frequency depends on the kernel. The timer writes raw PCs using an async-signal-safe write. It instruments only `ziran-compile build`, excludes dependency installation and inspection, and is never linked into the compiler. Raw PCs, executable load base/extent, per-address symbols and external-library sample counts are retained in `hotspots-large.json`.

The accepted diagnostic used compiler SHA-256 `8aa2e2b18fb54c8569f98300bd40b3dd8b7d599d810c454c730d15430257a9dc`. Entry hashes and the compiler hash remained fixed through both commands, and both images passed inspection. Breeze had 623 samples (130 external to the executable); its largest named functions were `held_types` 39, `analyze` 39 and `scan_kinds` 34. Practice had 248 samples (48 external), led by `scan_kinds` 16, `analyze` 14 and `held_types` 11. These are flat PC counts, including inlining into the reported function, not inclusive call stacks, phase medians or performance scores. The builds used fresh processes/private XDG roots with locked source installation outside the timer; OS caches were retained. Current images differ from older captures because app/dependency/compiler changes occurred, so their diagnostic wall times cannot establish a speedup.

A previous attempt is preserved as `hotspots-large.rejected.json` with `valid=false`: the shared compiler changed from `9f3305b6` to `8aa2e2b1` during the command. Its symbolic classification is unusable because the symbol file changed. It is excluded from conclusions. The accepted record passes sample accounting checks (raw count = named executable PCs + external PCs). A standalone known-hot-loop smoke check placed all 11 actual samples in the loop. The C helper passes strict C99 warnings and repository formatting. No visible-desktop capture or input was used.

To repeat, use a new output destination and keep the canonical compiler binary stable. The tools `addr2line` and `cc` must already be available. The sampler does not capture a complete dependency-source manifest, so it supports diagnostics rather than a paired performance claim.

```sh
python3 -B tests/benchmarks/platform-runners/compiler-speed-analysis/sample-hotspots.py   build/hotspots-new.json ../../waozi/breeze/app.tsx ../../waozi/practice/app.tsx --runs 1
```

Managed command receipts: accepted capture `48ec70964705d7463faadfd5f001a060577d`, rejected capture `8d8b7ca127a3a8b67bd89eb667d342111503`, known-loop smoke `310464e008ac775b09bf50b0113eae2e6590`, strict C/format check `ab83b31fc364a86c8bdfdb7918883b89746d`, final format/Python syntax `b81f13edb944db1aa136edd3ddb099a28f2f`.

The [builtin-membership experiment](members.md) was rejected: Practice showed no measured speed win, and both Breeze captures failed dependency stability. Exact patch and all rows are retained; no production compiler change ships.
