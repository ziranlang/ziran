# Shovey: archived ZX04 AOT versus stock LÖVE, 16 December 2026

This archived capture predates the [17 December comparison](shovey-current-20261217.md). The report and phase links below point to this batch’s original commit.

The fresh seven-pair rendered comparison measured **658.292 ms for ZX04 AOT
and 1,211.593 ms for stock LÖVE 11.5 with LuaJIT**: **1.840510×**.
The 2× target remains missed. At this batch's LÖVE median, ZX04 must reach
605.7965 ms, saving another **52.4955 ms (7.9745%)**.

The [scored JSON](https://git.waozi.xyz/ziran/ziran/raw/commit/7eed9890413e2f04d65869dd607ed64e3198131a/site/assets/shovey-benchmarks-linux.json) contains
all 26 metrics and all seven alternating pairs. Every rendered launch passed
the same checkpoints, finished 51 moves at cell 226, won Classic 1, and drew
75 result frames within 176 total frames. LuaJIT was active in every stock
LÖVE launch. Both sides also won all 176 campaign levels with identical
serialized final boards in each of the seven separate campaign launches.

| Median per run, milliseconds                | ZX04 AOT | Stock LÖVE |
| ------------------------------------------- | -------: | ---------: |
| Launch to exit, scored                      |  658.292 |  1,211.593 |
| Process CPU                                 |  612.432 |  1,000.844 |
| First completed draw                        |  260.412 |    362.918 |
| Campaign JSON load                          |   18.346 |      5.123 |
| Atlas JSON load                             |   23.556 |      3.902 |
| Winning move handler                        |   33.401 |     16.835 |
| Sum of measured move writes                 |    5.126 |    228.059 |
| Launch to exit minus each run's move writes |  653.086 |    984.477 |
| Campaign without normal drawing or saves    |  337.321 |    211.791 |

Subtracting the measured move-write spans from each individual process time
before taking medians gives **1.507423×**. This is an I/O-subtracted diagnostic,
not another benchmark score or a pure CPU result: other I/O, rendering,
startup and shutdown remain. It does not estimate what disabling saves would do.
Both participants used fresh save homes on the same ext4 root mount `/` under
`/var/tmp/harmony`. The historical batch used another scratch location; these
paired numbers do not isolate changes in compiler performance across batches.

## Campaign CPU gaps

The [separate seven-pair phase report](https://git.waozi.xyz/ziran/ziran/raw/commit/7eed9890413e2f04d65869dd607ed64e3198131a/site/assets/shovey-phases-linux.json)
is linked to the scored report's exact SHA-256. Its instrumentation adds the
same five monotonic timer reads per level to both participants. Its total
is independent of the uninstrumented campaign series above. Each column has
its own median, so the column medians need not sum to the total median.

| Phase, milliseconds | ZX04 AOT | Stock LÖVE | Extra time on ZX04 |
| ------------------- | -------: | ---------: | -----------------: |
| Board setup         |   45.812 |     11.922 |             33.891 |
| Actions             |  114.732 |     32.531 |             82.201 |
| Encoding            |   51.211 |      8.250 |             42.961 |
| Printing            |    0.325 |      0.337 |             -0.012 |
| Other process time  |  128.108 |    168.674 |            -40.567 |
| Total               |  339.289 |    220.694 |            118.594 |

Actions remain the largest absolute measured gap, followed by encoding and
board setup. In the rendered workload, campaign JSON and atlas JSON also take
longer on ZX04. The winning move handler takes 16.566 ms longer. These are
current workload measurements and identify where further optimization should
be verified; cleverWASM gains do not predict Shovey speed.

The separate launch-thread CPU replay recorded only 102 samples and 304 timer
overruns: 28 samples were in the AOT program, 20 in the native provider with
identity `b0d84ee3…`, 18 in libc, 14 in LLVM and 10 in the runner. This sparse
profile excludes blocked time, other threads and teardown and cannot support
precise per-function percentages. Entry counts are frequency, not time:
JSON `peek` entered 85,010 times and `skipSpace` 76,349 times. The replay
allocated 129,681 objects and accounted for 26,996,414 bytes; 11 collections
took 7.818 ms. These counters describe that replay, not every scored launch.

## What compiled and what was tested

The execution diagnostic recorded **407,605 compiled root-runtime closure
entries, zero interpreted entries**, across 704 entered bodies in a linked
image containing 2,931 bodies. The exact retained compiler and scored image
resolved the IDs:

| Body source          | Linked | Entered | Compiled entries | Interpreted entries |
| -------------------- | -----: | ------: | ---------------: | ------------------: |
| Game                 |  1,095 |     427 |          390,697 |                   0 |
| Package dependencies |  1,808 |     249 |           12,409 |                   0 |
| Benchmark hooks      |     28 |      28 |            4,499 |                   0 |

No dynamic-loaded closure entries were recorded. Native provider/host calls
and unentered bodies lie outside this execution proof. This does not prove
that every linked function executed or that the embedded Island guest ran.
The workload covers Classic gameplay, rendering, audio, checkpoint saves and
the full route replay. It does not cover profile UI, sign-in, purchases,
downloads or playing the Island guest.

Stock LÖVE runs the original Lua game and event loop on its own LuaJIT. Its
in-process bridge loads Shovey's shared ZX services, including Entity and
localization, using the same production provider libraries. Bridge startup,
memory and package costs count toward LÖVE. This is the application's actual
integration, not an assertion that stock LÖVE natively supplies those services.

## Inputs and verification

Managed capture `7b021ab642bcd807198c6de8989e2b56cf63` completed with code 0
at 22:55:21 UTC. It used the canonical game checkout, with no clone, worktree
or substituted game source. The compiler, runner, SDK sources, installed locked
packages, providers, game and toolchain bytes were frozen before and after.
All 4,979 source files, 14 tool binaries, 70 shared libraries and the actual
LuaJIT header dependencies remained unchanged. Post-score and post-phase
manifests are identical. The verifier checked 6,029 retained artifacts.

The captured SDK source revision was `428038e3814e15d81d87ee9e69e96ddaed382fa0`,
Shovey `70207252629fafb1e7787ad53985ec987e992136`, and the LÖVE module
`6c00d4d2cb21bd6428c9614cf1f1e0ebb5b2689e`, all clean in their measured scopes.
The capture started from harness milestone `adf554e09bb97b38775e92231f3324c1df3a2b97`;
concurrent documentation commits changed HEAD provenance without changing
the frozen input bytes. This includes the CLEAR/read03 and wide-result-budget
optimizations, the verified C99 argument lowering, window host changes and
the two focused Python fixes present at the coordinated source boundary.

| Input or evidence                     | SHA-256                                                            |
| ------------------------------------- | ------------------------------------------------------------------ |
| Scored JSON                           | `02a24eb657decccfee5d820feb106b6d94e888505e7666f889da98f557646db1` |
| Phase JSON                            | `a6fb90dec1495dd060e1d78e3dfa6c6f4fb5568a34dac79dc002c3ecd0f54d70` |
| Before manifest                       | `c1f0c11aba056f0404a2c2590db54b065109d960a5283e616a11e0f5a3b5a6a8` |
| After-score and after-phase manifests | `8477bc1f2afd9de207e8275db72cd9f57a6e1d529e03ad3a36b66e2138a37b14` |
| Compiler                              | `75013da293249dd696d9fd65fdd2e4917b553a6d98b8e2ad47c430f7aa589e71` |
| Packaged runner                       | `b0525769bdcd16832eed94bd030f3655aec3027f2844aaf704fbd912a300151f` |
| Scored ZX04 image                     | `ffe30e03003c7d96ad765cc10792344c1eacd4c73580684f9dfa2df7d9b927cf` |
| Scored AOT code                       | `447d96dea0bcfe1fd194661b0f86bc358a9c0d7e28b9ad3725256152eb844437` |
| Stock LÖVE executable                 | `00ad4c630ff3f7c3caff9fa7bf34ebade2f6bcac672afdc2a07a4a5bfe04d28a` |
| Stock LÖVE game archive               | `86cf56abcc0f37aea488f966eee79f954a11718094a3fdaa70bf7ea8a75f320d` |
| Service bridge                        | `f34ac3b1d01ec39363c1b28689def44a8df1d27a482f6ee82155ff2e04f2a8b2` |

The [input hash index](shovey-current-20261216-inputs.json) includes all frozen
repository revisions, tools, libraries, LuaJIT headers and per-provider hashes.
The [verification summary](shovey-current-20261216-verification.json) records
the diagnostics and body accounting. Complete source manifests, raw logs and
retained builds remain at `/var/tmp/harmony/shovey-current-20261216-v2` and
`/var/tmp/harmony/shovey-benchmarks-1jaewcuq`. The host was a Ryzen 9 9950X with
32,645,939,200 bytes RAM, private Xvfb, software GL, enabled game audio,
LÖVE 11.5 and LuaJIT 2.1.1737090214. Builds used `MAKEFLAGS=-j1`; one shared
lock covered builds and CPU timing. No visible desktop capture or mouse control
was used. The largest reaped child RSS was 650,555,392 bytes; this is a single
process maximum, not a whole-task simultaneous memory peak.

The earlier attempt failed before timing because default LuaJIT header discovery
was unavailable. The harness now checks the real headers before building and
records their hashes. This run used the official Debian development headers
matching the installed LuaJIT runtime via explicit include flags. Exact locked
package-cache reuse avoids repeated network restoration for scratch projects.
Seven workflow regression checks passed, and private browser verification checks
the current chart values, all 26 metrics, all 176 levels, pair focus, phase
medians, widths 1440/390/320 and both exact-byte JSON downloads.

The prior 688.601/1,360.766 ms (1.976×), campaign 362.332/235.088 ms and action
121.059/33.508 ms results are historical. Both participants ran faster in this
new batch, but the ratio fell. This is an observed cross-batch difference,
not a controlled attribution to any one compiler optimization.
