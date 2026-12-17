# Shovey 0.6.180 on Linux

The production ZX03 AOT configuration met the 2× launch-to-exit target in
one batch. **The unrendered campaign still took 60% longer on Ziran.** Keep
core execution and repeatability open. The backend experiments were disabled.

## Matched runs

[Samples and artifact digests](shovey-samples.json) cover all 26 metrics,
seven alternating pairs per scenario and a separate ZX profile. Times below
are medians in milliseconds. Each process had a fresh home and private Xvfb
display with software GL and audio enabled. Saves went to ext4. The OS page
cache was shared and left intact.

| Measurement                              |  ZX03 AOT | Stock LÖVE 11.5 |
| ---------------------------------------- | --------: | --------------: |
| Launch to exit                           | 1,456.645 |       2,957.466 |
| First draw completed                     |   519.401 |         712.294 |
| Frame interval p95                       |     8.551 |          37.651 |
| Winning frame                            |    91.038 |          82.973 |
| Winning key handler                      |    87.610 |          74.755 |
| Sum of move writes per run               |    13.330 |         925.985 |
| Launch to exit less those writes per run | 1,348.129 |       1,963.612 |
| Separate 176-level campaign              |   651.662 |         406.319 |

The [decision rule](acceptance.md#decision-procedure) compares the
fourth sorted sample on each side. The ratio was 2.0303× with 22.088 ms to
spare at the observed LÖVE median. Four of seven individual pairs reached
2×. Subtracting each run's timed move writes before taking medians gives
1.457×. This diagnostic leaves other I/O and synchronization in place.
It does not measure what would happen with saving disabled.

All 14 launches won with the same 51 keys, cell 226, 176 frames, 75 result
frames and exact checkpoint digest. Each move had one encode and a measured
write. The 0.6.180 reference and this batch agree on the input sequence,
frame numbers, final state and all 176 campaign boards. The older 0.6.179
encode count applies only to that version.

## Where the campaign loses time

A separate instrumented replay checked the same 176 level results in every
run. These medians cannot be added to the process times above.

| Phase                | ZX03 AOT | Stock LÖVE 11.5 | Extra ZX time |
| -------------------- | -------: | --------------: | ------------: |
| Apply 25,792 actions |  226.009 |          51.882 |       174.127 |
| Encode final states  |   89.181 |          15.054 |        74.127 |
| Set up boards        |   75.111 |          17.948 |        57.163 |

Action processing remains the largest measured gap. Halving this batch's
gap requires 138.946 ms or less. The [earlier measurement](README.md#what-the-measurements-tell-us)
was 223.551 ms for Ziran and 54.312 ms for LÖVE. The new batch does not
show a gain in moves. Setup and encoding took less time than before, but
the two batches do not isolate a single change. The [follow-up replay](move-checks.md) isolates
the effect of optimizing small numeric checks on the action loop.

## What ran

Only the stock LÖVE participant uses LuaJIT. Its [benchmark bridge](../../tests/benchmarks/applications/shovey/bridge.c)
needs LuaJIT headers to expose the shared service providers to the Lua game.
All seven LÖVE runs reported LuaJIT enabled. All seven ZX runs reported no
LuaJIT. The packaged ZX runner, game library and providers have no direct
LuaJIT library dependency.

| ZX root closure group         | Linked bodies | Bodies entered | Compiled entries |
| ----------------------------- | ------------: | -------------: | ---------------: |
| Game, configuration and entry |         1,095 |            427 |          497,438 |
| Imported modules              |         1,776 |            246 |           12,424 |
| Benchmark harness             |            28 |             28 |            4,499 |

The separate replay counted 514,361 compiled entries and zero interpreted
entries. The groups come from joining the image's function table to the
runtime counts by ID. These counters exclude native host work. Counts are
not costs. The 196 CPU samples cover only the launch thread and do not
establish which functions dominate the unrendered campaign.

## Build provenance

The SDK checkout had ongoing edits and advanced between the build and the
measurements. The evidence records both revisions and hashes the retained
compiler, images, runner, libraries and game lock. Do not attribute the result
to one compiler change. Production packaging took 219.9 seconds. After both
ZX packages were built, the stock bridge needed matching development headers.
It was built with those headers in scratch. Measurement resumed with the
retained artifacts before the first timed launch. No samples were discarded.
The instrumented packaging duration was lost and is recorded as null.
