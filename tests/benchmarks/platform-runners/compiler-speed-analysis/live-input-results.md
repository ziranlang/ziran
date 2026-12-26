# Block input classification experiment

The prototype classifies 32 registers together with portable C99 bit operations. Three bit planes saturate live-block counts at five, while two masks distinguish one defining block from multiple defining blocks. It retains the original early rejection and the first live-block test. The fixed temporary array uses 128 stack bytes and allocates no heap memory.

This is a component experiment, not a whole compilation result. `live-input-kernel.json` retains all 96 observations, source hashes and iteration counts. Sixteen pairs alternate arm order, use process CPU time and include the same array reset in both arms. The function is called through a volatile pointer and its outputs are observed.

| Matrix | Registers / blocks | Scalar ns / call | Bit parallel ns / call | Ratio |
|---|---:|---:|---:|---:|
| Tiny | 32 / 4 | 66.92 | 45.12 | 1.48× |
| Dense | 1,024 / 512 | 5,652.50 | 2,219.25 | 2.55× |
| Sparse | 8,192 / 4,096 | 17,517,692.50 | 2,095,332.50 | 8.36× |

`live-input-differential.c` compares the complete spill and flow arrays against the original register-by-block loop: all 589,824 exhaustive eight-block threshold/definition/last-definition cases and 20,000 deterministic dense, sparse and partial-word matrices matched. It covers named registers, ignored spill slots and zero register/block counts. Strict C99 `-O2 -Wall -Wextra -Werror` and repository format checks passed in managed command `ee7eace73a836034bfc9343794d5ba748490`. The production integration was subsequently measured and rejected as described below. No whole-build gain is claimed.

## Actual application decision: rejected

The production candidate and fine scopes are preserved in `live-input-production.patch`; `live-input-control.patch` adds only the original scalar loop and a diagnostic environment switch to that candidate. `live-input-control.py` regenerates the latter after applying the production patch. The live compiler contains neither patch. `live-input-production-oracle.c` tests the archived production header. No classifier code was landed in the compiler.

`live-input-breeze.json.gz` is a completed capture with `valid=true`: twelve inspected images have one SHA-256. Four alternating unprofiled pairs are separate from two profiled pairs. Each build used a new direct compiler process, a private XDG cache and no C99 compiled cache; locked source installation and image inspection were outside the timer. OS caches were retained. The binary was fixed at SHA-256 `dc04aa36d31cc5719c83f7e298fd513f774c704d78b5b693178ddc620927fd9c` throughout the accepted case.

| Breeze metric | Original scalar | Bit parallel |
|---|---:|---:|
| Unprofiled wall median, ms | 1862.266 | 2021.486 |
| Unprofiled CPU median, ms | 1849.409 | 2015.367 |
| Largest-child peak RSS median, MiB | 573.45 | 572.74 |
| Profiled classifier time, first / last ms | 4.542 / 5.073 | 3.531 / 3.840 |

The component got faster, but full wall time regressed 8.55% and CPU time regressed 8.97% in this capture. These four pairs on a shared host do not establish why the whole build slowed; they establish no reproducible application benefit. The additional production algorithm was removed. Its roughly one millisecond component saving cannot meet the 2× goal on these apps.

`live-input-pairs.rejected.json.gz` retains all 23 rows from the earlier five-case attempt. Its first profile pairs matched for Breeze, Practice, React, Python and Lua; a later Practice image changed and the run stopped. `live-input-practice.rejected.json.gz` retains eleven further rows from a separate attempt interrupted by replacement of the shared compiler. It is invalid. Subsequent Python/Lua/React attempts stopped before any measurement because the new executable lacked the diagnostic switch. Do not combine these observations into accepted speedups. The driver was amended between attempts to retain module hashes and changed-file/error details even on failure; each manifest records its driver hash.

The manifests record inputs at capture start and executable identity, rather than a guaranteed compiler build preimage. Other compiler source edits were active during this session. They cannot alter a frozen executable, and both comparison arms ran that same executable. Module/header hashes collected from profiled builds are retained, including normalized private dependency paths.

## Profiling overhead discovered

Large-app diagnostic profiles were substantially slower than ordinary builds of the same image: about 3.5–3.7 seconds versus 1.7–2.1 seconds for Breeze here. At this revision, `core/profile.c:record` linearly searched every phase/module record on every nested event, before starting the new scope's clock. That lookup is charged to its parent scope. The large exclusive `encode.analysis` and `encode.lower` figures therefore include instrumentation overhead and cannot directly rank production hotspots. Unprofiled controls and interrupted-PC samples remain separate evidence. A profiler lookup index is being tested independently; any instrumentation speedup must not be called a normal compilation speedup.

Managed receipts: initial production oracle `9fd60b4c107df48461adc8c594eadb00e483`, diagnostic build `1eba780bf10ed2765a016ade57a2c625e8e8`, rejected broad capture `2c62c175218c529fb0b8dd8e6ca3ad612d3e`, accepted Breeze and interrupted subsequent attempts `5142bfc3e41f58b824b868d4465440137923`. Production restoration `cca4c640f1fda7afc736607f0eb4be21790b` passed and verified all diagnostic switches absent, SHA-256 `9c94726d90e59ba94fd70810710ade62d63e454fe5b5ebc3eea80ad6627dc0bc`. Compiler and module sources have concurrent owners; restoration preserved their edits.

Archive review `c869cf31f352d14909055841615c1992ba8e` independently verified all accepted rows, self-time accounting and exclusions, compiled the exact archived production header, repeated all 589824+20000 differential cases, and passed format/Python syntax checks.
