# Habits check-in on Android

One exploratory run per build and size, on a Moto e6 play using the offline
ARMv7 AOT timing package `xyz.waozi.inbx`. All runs use the same portable
image built from Breeze `375d0e477` and Habits `ee8ab89` with local modules.
The Android host was rebuilt for each change. The second and third builds
used the first build’s exact image and checked generated service manifests
because the app manifest was being edited concurrently. These are diagnostic
builds and have no release signing or distribution role.

Use Breeze `benchmarks/moto-habits.py` with synthetic histories of 730 days
per habit. `first_check_in` opens the tab after launch, taps the first day,
waits 15 seconds at 60 habits or 25 at 200, then toggles it three more times.
The harness checks the saved completion set after every tap. Do not infer a
percentile or a change in user-visible latency from one cold tap per size.

## Columns in check-ins.csv

- Dispatch measures the native handler. For 281 and 282, temporary monotonic
  timers surround `zx_ui_tree_refresh` and `bundle_layout_all` inside dispatch.
  Each recorded tap had one of each. Their durations are part of dispatch.
- Nodes counts the final tree. Style calls count `apply_style`, including the
  linked-tree pass. Restored counts descendants transferred by `restore_region`.
  Matched counts the subset with proven initial styles. Candidates counts nodes
  in the prior style snapshot eligible for comparison before the build.
- Presentation bounds use the Android uptime bridge and SurfaceFlinger after
  the correlated swap. This estimates the first displayed response. The test
  does not inspect the pixels of that frame. File sync is an upper bound from
  the JSON observer. It cannot isolate the earlier SQLite transaction.
- Build 281 uses Ziran `921840600`. Build 282 adds `8c0a2c9ae`. Build 283 adds
  the NEON text bounds scan from `8fab54641` and removes the temporary UI timing probes. Empty
  values are unmeasured. Android input and frame timing remain enabled.

## Linux regression

`python3 tests/ui/random_tree.py` compares fresh and reused trees including
inherited colors, row positions, layout, clicks and accessibility. With the
same enhanced fixture and 800 edits, the previous reuse path called
`css_compute` 1,153,028 times and the new one 1,088,460 times. Both performed
549 in-place updates. The from-scratch control made 3,316,126 calls. The
sanitized 400-step comparison and 40,000-step memory check also passed.

## Text bounds on the Moto

Compile `tests/android/text_mask.c` with NDK 28.2 `armv7a-linux-androideabi21-clang`
using `-std=c99 -O2 -mthumb` and run the executable on the Moto. The synthetic
bitmap test checks 1,285 cases against a scalar reference before timing three
batches of 3,000 scans each. The table gives median CPU microseconds per scan.
These times exclude rasterization, texture creation, layout and presentation.
AArch64 code was cross-compiled and inspected, but not run on hardware.

| Pixels | Reference | NEON |
| --- | ---: | ---: |
| 48 × 64 | 16.04 | 5.06 |
| 96 × 64 | 40.39 | 11.45 |
| 192 × 64 | 87.35 | 22.29 |

## Interpretation

The first tap at both sizes restored 421 descendants out of 602 nodes. Build
282 could compare 601 previous nodes but no restored subtree passed the full
initial-style test on those taps. First-tap style calls fell only from 616 to
613. By the third tap the counts were 453 and 452, down from 616. Matching
styles for the surrounding tree helps on later taps, but timing the remaining
row work and layout separately is still necessary.

## SHA-256 identities

| Artifact | Digest |
| --- | --- |
| Portable image | `f34255ef9f7dd11e37d9525c588aa81bd5634b9e0775a571a79984e326effc4a` |
| 281 | `d99b15353753d1022a0d27ce31c2c87b437f1d91aa1dabd72a4e4c0701461d21` |
| 282 | `ab253204a6d4c32732f7aa65cead3b14906dc7fd3543e0892e2375d0f206601d` |
| 283 | `414d14dfc0dff5bea9b3cd34e011b8977e58c01df42bcc69bfd6a5248a8669ce` |

## Retained style recovery on Moto

[All 32 taps](style-recovery.csv) use the same fixture protocol above and
portable image SHA-256 `f34255ef9f7dd11e37d9525c588aa81bd5634b9e0775a571a79984e326effc4a`.
Build 284 measured the existing ordered style reuse. Build 285 recorded a
fresh initial style after a restore miss. Build 286 also kept initial styles
when interaction restyling crossed an unobserved focus path. Build 287
applied the same focus test during tree comparison (`b006f3ad9`). All four
included temporary tree counters. Only 286 and 287 timed layout and replay.
Compare operation counts directly. Timing includes instrumentation and one
launch per size, so small differences need replication.

Each row joins the tap dispatch interval to one tree refresh and, when
instrumented, one layout. `applied` counts style applications. Columns from
`nosnapshot` through `descendant` group rejected descendants by the first
failed reuse check. They sum with `matched` to `restored`. Layout hits count
calls, including repeated passes over the same rows. `layout_nodes` counts
aggregate nodes covered by those calls. Replay time is part of layout time.
Empty fields indicate unmeasured values. Presentation and save bounds have
the same limitations as in check-ins.csv.

First taps went from 613 applications to 54 at 60 habits and 53 at 200.
Both reused 402 of 421 restored styles. Later taps reused all 421. Across
six later taps per build, median refresh was 26.18 ms in 284 and 24.87 ms
in 287. Median dispatch was 62.32 and 61.25 ms. The corresponding median
presentation upper bounds were 110.6 and 110.1 ms. The reduction in style
work alone did not bring the first response under 100 ms.

The final Linux random tree run made 1,086,210 style computations over 800
edits. It passed the sanitized comparison and the 40,000-step memory check
(144,868 to 151,216 KiB peak after 4,000 and 40,000 steps). An earlier
recovery-only trial exceeded the 5% growth threshold at 5.92%.

## Named day updates on the Moto

`day-bindings.csv` records four check-ins per size and build with the same
`moto-habits.py` protocol. Build 290 uses Habits `2e1b3f0`, the Breeze changes
in `640ebe71d`, and Ziran's named bindings in `58a7e1016`. Build 291 uses the
same Habits code, Breeze `f20c19d21` and Ziran `26adfc277` with structural
selector candidate reuse. Both include temporary Android timing probes. The
later launcher username change was outside these measurements.

- `mounted` includes hidden check images that keep the cell shape stable.
  `refreshed` sums the producer ranges for the cell, wallet and progress
  indicator. The runtime still visits other nodes for storage, styles and layout.
- `patch_ms` measures `zx_ui_refresh_targets` from logcat's millisecond
  timestamps (about 1 ms uncertainty). `pre_layout_ms` and `layout_ms` time
  the binding frame before and during `bundle_layout_all` with CLOCK_MONOTONIC.
  `ui_ms` sums these intervals. It excludes gesture processing, model updates,
  rendering and presentation. Dispatch includes those UI intervals.
- `received_to_dispatch_ms` starts at native receipt. Swap and presentation
  bounds start at Android event time. The save bound uses the JSON observer.
  Each size has one cold sample. Keep outliers in comparisons.

Build 291 reduced the estimated first response from 133–135 to 115–117 ms
at 60 habits and from 135–137 to 112–114 ms at 200. Both first swaps returned
within 81 ms. The 100 ms presentation target remains open. In a separate
60-habit run with build 289, settled screen captures alternated between
2,085 and zero selected pixels on each tap. Those captures do not identify
the first frame containing the change.
