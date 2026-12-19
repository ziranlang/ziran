# Shovey: archived ZX04 AOT versus stock LÖVE, 17 December 2026

This historical capture predates the ZX01 rename. The raw downloads retain the original image labels, filenames and digests. These timings describe the 17 December build only.

The seven-pair rendered comparison measured **716.044 ms for ZX04 AOT and 1,536.698 ms for stock LÖVE 11.5 with LuaJIT: 2.146094×**. The **2× target is met in this capture**. Twice the ZX04 median is 104.610 ms below the LÖVE median, leaving 52.305 ms of ZX04 headroom against this batch’s 768.349 ms target budget.

The [scored JSON](https://git.waozi.xyz/ziran/ziran/raw/commit/e961319f801636d088d66fd00cfe99269cacd841/site/assets/shovey-benchmarks-linux.json) records all 26 metrics and seven alternating pairs. All 14 rendered launches passed the identical checkpoints, completed 51 moves at cell 226, won Classic 1, and drew 75 result frames within 176 total frames. LuaJIT was active in every stock launch. Both participants also won all 176 campaign levels with identical serialized final boards in each of seven separate campaign launches. No pair was discarded; the slower first pair remains included.

| Median per run, milliseconds                | ZX04 AOT | Stock LÖVE |
| ------------------------------------------- | -------: | ---------: |
| Launch to exit, scored                      |  716.044 |  1,536.698 |
| Process CPU                                 |  635.022 |  1,021.649 |
| First completed draw                        |  289.535 |    407.157 |
| Campaign JSON load                          |   18.823 |      5.157 |
| Atlas JSON load                             |   24.026 |      4.151 |
| Winning move handler                        |   37.958 |     43.179 |
| Sum of measured move writes                 |    6.369 |    442.619 |
| Launch to exit minus each run’s move writes |  709.923 |  1,089.688 |
| Campaign without normal drawing or saves    |  340.516 |    213.230 |

Subtracting each run’s measured move-write spans before taking medians gives **1.534938×**. This diagnostic retains other I/O, rendering, startup and shutdown. It is not a pure CPU measurement, a second benchmark score, or an estimate of running with saves disabled. Both sides used fresh save homes on the same ext4 root mount `/` under `/var/tmp/harmony`.

## CPU bottlenecks

The [separate phase JSON](https://git.waozi.xyz/ziran/ziran/raw/commit/e961319f801636d088d66fd00cfe99269cacd841/site/assets/shovey-phases-linux.json) links to the scored JSON by its exact SHA-256. Both sides receive the same five monotonic timer reads per level. These launches are separate from the uninstrumented campaign series. Each column has its own median, so column medians need not sum to the total median.

| Phase, milliseconds | ZX04 AOT | Stock LÖVE | Extra time on ZX04 |
| ------------------- | -------: | ---------: | -----------------: |
| Board setup         |   44.313 |      9.773 |             34.540 |
| Actions             |  118.180 |     29.315 |             88.865 |
| Encoding            |   49.548 |      8.114 |             41.435 |
| Printing            |    0.537 |      0.325 |              0.213 |
| Other process time  |  130.388 |    168.519 |            -38.130 |
| Total               |  338.173 |    214.455 |            123.717 |

Actions remain the largest measured CPU gap, followed by encoding and board setup. The unrendered campaign remains slower on ZX04, 340.516 versus 213.230 ms. Campaign and atlas JSON parsing are also slower. The rendered launch-to-exit win does not establish faster game logic, and cleverWASM or native-leaf gains do not predict Shovey speed.

The separate launch-thread CPU diagnostic retained 111 samples and 320 timer overruns: 28 samples were in libc, 27 in the AOT program, 19 in provider `272c2cf784d3ff472c86df9c3f646d183f159261b0a96ed3d989588bc0b0bdb8.so`, 14 in LLVM and 9 in the runner. This sparse profile excludes blocked time, other threads and teardown; it cannot support precise function-time percentages. The diagnostic allocated 127,998 objects and accounted for 26,853,070 bytes; 11 collections took 11.213 ms. These counters describe that replay, not every scored launch.

## Execution and workload scope

The separate untimed execution replay recorded **407,595 compiled root-runtime closure entries and zero interpreted entries**, across **704 entered bodies out of 2,931 linked bodies**. The retained compiler and exact scored image resolved the body IDs.

| Body source          | Linked | Entered | Compiled entries | Interpreted entries |
| -------------------- | -----: | ------: | ---------------: | ------------------: |
| Game                 |  1,095 |     427 |          390,697 |                   0 |
| Package dependencies |  1,808 |     249 |           12,399 |                   0 |
| Benchmark hooks      |     28 |      28 |            4,499 |                   0 |

No dynamic-loaded closure entries were recorded. Native host/provider calls and unentered bodies are outside this execution proof. It does not establish that every linked body ran or that the embedded Island guest ran. Actual scope is Classic gameplay, input, rendering, audio, checkpoint saves, the result screen and all 176 authored campaign routes. Profile UI, sign-in, purchases, downloads and playing the Island guest are outside this comparison.

Stock LÖVE executes the original Lua game, event loop, graphics, audio and saves on its own LuaJIT. Its in-process bridge loads the application’s shared ZX services, including Entity and localization, through the same production providers. Bridge startup, memory and package costs count toward LÖVE. This is Shovey’s actual integration; stock LÖVE does not natively provide those services.

## Frozen inputs and verification

Managed capture `acf30b58fa55efae30218a80089f2f098ed8` ran from 10:07:23 to 10:09:55 UTC and completed with code 0. It used the canonical game `/mnt/storage/Projects/waozi/shovey`, with no clone, worktree or substituted source. The actual compiler, runner, SDK, providers, installed game packages, game and toolchain inputs were frozen before scoring and checked after scoring and phases: **4,982 source files, 14 tools and 70 shared libraries**, plus actual LuaJIT header dependencies. All source and tool bytes remained unchanged; after-score and after-phase manifests are byte-identical. The independent verifier checked **6,029 artifacts**.

The capture began at root revision `a4bb7effd60c0920cc308654cd9fe99e65bcc092`; a documentation-only commit moved HEAD to `2d81980831216d7a91f34f4a4d90b716951b5f1e` without changing any frozen input bytes. The SDK had in-progress runtime edits: exact per-file hashes, rather than a clean-commit claim, identify the tested tree. Game revision `27d4788f26a8a98c64589c0e657eee5cfe8581d0` and LÖVE module `6c00d4d2cb21bd6428c9614cf1f1e0ebb5b2689e` were clean. The captured tree includes CLEAR/read03 `354e3847514d61d1501731704527b7ed8c7f7724` and wide-result-budget `1495e25669ddc76b6d6fc29bfc874e6d106c571e` plus current runtime work. This comparison does not attribute the ratio to a specific optimization.

| Input or evidence                     | SHA-256                                                            |
| ------------------------------------- | ------------------------------------------------------------------ |
| Scored JSON                           | `d643d8846984608576750de1d4e5f9dc46f26ba0db8cd415a4a0836be2f1d2d8` |
| Phase JSON                            | `cf6b26389980846d99a097d2c3fd6d4d786696d56d8bc17bcc33832562d0a8ca` |
| Before manifest                       | `ed5c1f5ace97566bcd6276bda53091c4c21d5912fc9a1a2a48308e9d11b1ce39` |
| After-score and after-phase manifests | `16bdbf2fa67fe9c7346c0bfc58d51f622e06e66b8f6425375c26656973b54344` |
| Compiler                              | `517cb8323c3b001bca0ef0e592227946d0ff98bb1d0093f7f76e33868f59aaae` |
| Runner                                | `3d02603d2f20d5fde07ddc3f399c57744c1b8f57c6e3ef66eea8e8419bde7a5b` |
| Scored ZX04 image                     | `3295df8541fae30197023043232984be700df923d5736dfd4eac1c0c0d47ec41` |
| Scored AOT code                       | `f10352075a7831d54627bd435bf1ca18194f3728acb5ad769caf897988b50a7f` |
| Stock LÖVE executable                 | `00ad4c630ff3f7c3caff9fa7bf34ebade2f6bcac672afdc2a07a4a5bfe04d28a` |
| Stock LÖVE game archive               | `880ef253c9271e365e905e678b9675f88dbefa2e522349d6801bd81f729372ab` |
| Service bridge                        | `c59c060e13dc733a8a9ee36faaaedca5734cf5bc24e850dfd8ce512a73d684c7` |

The [input index](shovey-current-20261217-inputs.json) preserves every frozen source-file hash, repository provenance, toolchain, library, header and provider hash. The [verification summary](shovey-current-20261217-verification.json) records medians, diagnostics and execution accounting. Raw evidence and builds remain outside the site at `/var/tmp/harmony/shovey-current-20261217` and `/var/tmp/harmony/shovey-benchmarks-ulodrsxq`.

Independent verification and private headless browser command `28a5605d72e5fc57acca40a3cf4afbb055dc` completed with code 0 at 10:12:40 UTC. It checked all 26 metric sections, seven pair focus controls, 176 levels, 16 phase rows, exact phase medians, widths 1440/390/320 and both exact-byte JSON downloads against staged fresh evidence. No visible desktop capture or mouse control was used. Site asset publication is a separate coordinated step.

The host was a Ryzen 9 9950X with 32,645,939,200 bytes RAM, private Xvfb 1024×1024 with software GL and no vertical sync, enabled game audio, LÖVE 11.5 and LuaJIT 2.1.1737090214. This measures draw-completion boundaries, not physical display presentation or phone performance. All builds and timings used one shared lock and `MAKEFLAGS=-j1`. Admission used a conservative 8 GiB task allowance plus 2 GiB headroom; the largest reaped child RSS was 642,932,736 bytes, a single-process maximum rather than a simultaneous whole-task peak.

The earlier 688.601/1,360.766 ms (1.976×) and 16 December 658.292/1,211.593 ms (1.840510×) batches are historical. Both rendered medians are higher in this batch, while the ratio passes 2×. Save-write variation contributes substantially. These are separate batches, not a controlled attribution of gains or regressions to one compiler change.
