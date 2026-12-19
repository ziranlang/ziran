# Shovey 0.6.180 ZX04 comparison after loop planning and guarded bitwise

Measured on 16 December 2026 (`2026-12-16T14:16:35Z` game/campaign,
`2026-12-16T14:20:01Z` phases) on Linux x86-64 with private Xvfb displays,
software GL (`LP_NUM_THREADS=2`), audio enabled, and ext4 scratch under
`/home/wao/.cache/ziran/shovey-zx04-IoBrD0`. This run follows loop-planning fix
`0a8f2b905` and guarded LLVM bitwise lowering `42d17892d` at Ziran
`f879bd148fb6` (dirty `src` and `modules/love`), `modules/love` `f45e2e462e53`
(clean), and Shovey `70207252629f` (clean). Previous evidence from `5ab6a72a61e0`
in `site/assets/shovey-*.json` and `plans/zx01/migration*.{md,json}` is
preserved unchanged.

Artifacts:

- Game and campaign report: [shovey.json](shovey.json)
  (`sha256: 8c19a2bbf7d199cc71e01411b4ca106eed71db35de28ef0ba636f56f5de54d4d`)
- Campaign phase diagnostic: [shovey-phases.json](shovey-phases.json)
  (`sha256: de3eead61880ff04fc10ab00b5cfb99ae48bcafa4b18e7ab65ea83262ae08cb1`,
  bound to `shovey.json` by `report_sha256`)

## Rendered Classic 1 (2× target missed)

All 14 runs (7 alternating pairs) passed every validation check with matching
51 moves, cell 226, 176 frames, 75 result frames, and exact `local.campaign`
SHA-256 `0aa0b3750611bb1bdf9d292cc880c5cf31121d1a761f8ba56a256f00c74dedc3`
(identical to `5ab6a72a61e0`). Stock LÖVE 11.5 reported `LuaJIT 2.1.1737090214`
enabled in all 7 runs; ZX04 AOT reported no LuaJIT.

Under the [acceptance decision procedure](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/acceptance.md#decision-procedure),
**the 2× target is missed** at **1.704538×** (**1,729.492 ms** ZX04 AOT vs
**2,947.984 ms** LÖVE, 255.500 ms above half the LÖVE median). ZX04 won 7/7
pairs and reached 2× in 2/7 pairs (pairs 5 and 7). Host contention and storage
latency spiked during pairs 4–7 (ZX pairs 1–3 were 1,342.7–1,524.9 ms; pair 6
spent 697.1 ms in writes; LÖVE pair 5 spent 2,003.9 ms in writes). All seven
pairs are retained without filtering.

Medians in milliseconds unless noted:

| Metric                              |  ZX04 AOT (new) | LÖVE 11.5 (new) | ZX04 AOT (`5ab6a72`) | LÖVE 11.5 (`5ab6a72`) |
| ----------------------------------- | --------------: | --------------: | -------------------: | --------------------: |
| Launch to exit                      |       1,729.492 |       2,947.984 |            1,312.062 |             2,482.758 |
| Move writes summed per run          |          21.519 |         607.930 |               13.041 |               582.569 |
| Launch to exit minus per-run writes |       1,665.636 |       2,340.054 |            1,301.681 |             1,900.189 |
| Process CPU time                    |       1,228.540 |       1,988.394 |            1,188.507 |             1,843.862 |
| First draw completed                |         635.903 |         839.064 |              514.904 |               709.290 |
| Game load                           |         222.061 |         209.630 |              207.332 |               175.050 |
| Campaign loading / Atlas JSON       | 56.888 / 46.580 |  18.189 / 8.429 |      57.292 / 45.803 |        16.783 / 7.798 |
| Level solve                         |         350.932 |       1,112.565 |              314.736 |               943.228 |
| Frame interval median / p95         |  2.330 / 10.276 |  6.430 / 26.290 |        2.384 / 8.350 |        5.985 / 21.699 |
| Winning frame / winning key handler | 96.384 / 94.243 | 77.202 / 69.894 |                    — |                     — |
| Peak RSS (bytes)                    |     235,233,280 |     281,657,344 |          238,288,896 |           283,049,984 |
| Benchmark footprint (bytes)         |      35,261,516 |      26,550,752 |           34,583,888 |            26,285,580 |

## 176-level campaign and phase breakdown

All 14 campaign runs and all 14 `phases.py` runs won all 176 levels over 25,792
actions with identical `rows_sha256`
`9bb4ad0d3fcc6946ea507fd7c52633dd22dff07d0ce05b20754e97364f3ea7de`, matching
`5ab6a72a61e0`.

- Unrendered campaign medians (without phase probes): **768.482 ms** ZX04 AOT
  (CPU 766.214 ms) vs **499.419 ms** LÖVE (CPU 394.757 ms), a **1.5388×** LÖVE
  advantage (prior: 765.794 vs 438.061 ms, 1.7481×). ZX pairs 1–5 ran
  704.9–833.3 ms while pairs 6–7 spiked to 1,275.9 and 1,280.5 ms wall time
  (816.1 and 870.9 ms CPU).
- In the separate `phases.py` replay on the exact retained scratch, ZX04 action
  time fell by **69.734 ms (−22.2%)** versus `5ab6a72a61e0`, reducing the
  action-phase gap against LÖVE from +257.013 ms to +191.063 ms.

Phase medians in milliseconds (`phases.py`, 7 alternating pairs):

| Phase                           | ZX04 AOT (new) | LÖVE 11.5 (new) | ZX04 AOT (`5ab6a72`) | LÖVE 11.5 (`5ab6a72`) |
| ------------------------------- | -------------: | --------------: | -------------------: | --------------------: |
| Setup                           |         86.742 |          18.369 |               92.956 |                19.780 |
| 25,792 actions                  |        244.679 |          53.616 |              314.413 |                57.400 |
| Encode final boards             |        104.126 |          14.509 |              108.183 |                15.299 |
| Print                           |          3.634 |           0.944 |                1.583 |                 0.955 |
| Other (launch, parse, teardown) |        274.092 |         359.088 |              259.353 |               386.976 |
| Total with probes               |        723.945 |         447.169 |              775.357 |               481.325 |

## Compiled-body execution and CPU profile

The separate untimed diagnostic replay on `shovey.zx` (`d3a76e88a988`) and
`program.so` (`df102ba3942e`) ran in tier `compiled` with **463,964** compiled
root-closure entries and **0** interpreted entries (`loaded: [0, 0]`). Joining
profile counts against the instrumented image's function table (2,903 linked
bodies, 703 entered; native providers and host work are outside these counts):

| Source                      | Linked bodies | Distinct compiled bodies entered | Compiled entries | Interpreted |
| --------------------------- | ------------: | -------------------------------: | ---------------: | ----------: |
| Shovey                      |         1,095 |                              427 |          446,825 |           0 |
| Dependencies (`package://`) |         1,780 |                              248 |           12,640 |           0 |
| Harness (`bench/`)          |            28 |                               28 |            4,499 |           0 |

Heap profile: 133,064 allocated objects (27,462,250 accounted bytes), 40,055
peak objects, 30,733 end objects, 11 collections (26.837 ms total GC, 6.583 ms
longest). Launch-thread CPU sampling recorded 216 samples with 668 timer
overruns (`libc.so.6` 47, `program.so` 45, love provider 31, `libLLVM.so.19.1`
30, `ziran-run` 27; top compiled functions `board.draw` 4, `json.lua::peek` 3).
Build times outside the score: 54.9 s production build, 45.641 s instrumented
AOT build (`ziran-compile` `fefbc993e628`).

## Calls in the saved image

I reopened the instrumented ZX04 image with its original compiler and matched
all 703 entered function IDs and counts in `runs/diagnostic/entries.tsv` to
`participants.zx.execution.functions` in [the report](shovey.json). The image
hash matches `artifacts.zx.bench_image.sha256`. The production image has a
different entry and function numbering. Use the instrumented one for this join.

The graph has 207 modules, 2,903 functions and 353,293 instructions. Of the
463,964 compiled entries, 451,748 (97.4%) went to 384 bodies with captures.
The JSON module accounts for 218,191 entries and the rules module for 134,256.
These are counts from the rendered diagnostic. They do not measure CPU time
or describe the distribution in the unrendered campaign.

| Function ID | Entry                    | Compiled calls | Captures | Blocks | Instructions |
| ----------- | ------------------------ | -------------: | -------: | -----: | -----------: |
| 405         | `json.lua` → `peek`      |         85,010 |        6 |      4 |           44 |
| 407         | `json.lua` → `skipSpace` |         76,349 |        7 |     17 |          130 |
| 540         | `rules.ShoveyColorGoal`  |         38,601 |        2 |      2 |           20 |
| 691         | `atlas.draw`             |         31,800 |        1 |     12 |          230 |
| 557         | `rules.ShoveyGateColor`  |         26,571 |        2 |     10 |           94 |

In function 540, `cell.get` reads the captured `rules` table. `text.const`
selects string 1414 (`ShoveyGoalBlock`). Intrinsic 32 looks up that key and
intrinsic 38 calls the result with the tile kind. Intrinsic 36 compares the
returned value to zero. Function 539 is the source implementation, but the
caller reads the current table field on every invocation. Replacing the field
between calls must affect the next result. Similarly, `peek` can call a buffer
refill and then resolve `string.sub` from the current environment.

The [numeric inliner](../../../src/compiler/inline_number.h) requires private
declaration-only bindings and proven numeric parameters. The resulting caller
graphs can contain just arithmetic.
The game initializes mutable tables and publishes closures. A name match cannot
justify substituting a fixed callee here. Preserve the field read and guard the
actual closure identity before specializing a call. Recheck after any callback
or write that can replace it.

To reproduce the join from the retained benchmark directory, run
`ZIRAN_ROOT="$SDK" ./ziran-compile inspect shovey/build/shovey.zx --graph`.
Index the graph functions by the zero-based profile ID and resolve `module`
through the top-level module array. Count instructions across all blocks once
per body. Host and provider calls do not appear in these entry counts.
