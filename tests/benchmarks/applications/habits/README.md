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
