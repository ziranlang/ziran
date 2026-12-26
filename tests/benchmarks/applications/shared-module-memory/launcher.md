# Linux launcher image reuse

The opt-in experiment uses compiler `bb76d1f`, runner `3e138d9` and SDK `80f5056e1`. It addresses repeated launches of **one existing file**. Standalone Workbook and Werkzeug have different images. The [native host experiment](static.md) addresses a separate cost.

## First matched comparison on Omega

The same compiler, renderer and app hashes are required across both arms. Four independent processes opened on a private display. Each Workbook edited a different 4,097-row document and verified the save before and after closing. Before launch the external converter drops the chart, so these checks cover cells only. Breeze checks window rendering and close. Each population settles for two seconds after `instances.launch`. Combined PSS includes the app process trees. No service runs for discovery.

| App | Windows | Private KiB | Shared KiB | Net saved KiB | Image saved KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Breeze | 1 | 187653 | 187256 | 397 | 0 |
| Breeze | 2 | 371474 | 346210 | 25264 | 21296 |
| Breeze | 4 | 751776 | 685039 | 66737 | 63888 |
| Workbook | 1 | 140257 | 141282 | −1025 | 0 |
| Workbook | 2 | 266397 | 264920 | 1477 | 696 |
| Workbook | 4 | 511459 | 508779 | 2680 | 2088 |

This is one shared-first pair per app. Private runs had four backing objects at four windows. Both opt-in runs retained one. Differences beyond the image can include unrelated memory fluctuations. The one-window Workbook increase and small total Workbook benefit need repetition. `results/missed-launch` retains a rejected earlier build that interpreted a document argument as the program path. All four images stayed private. The corrected driver path comes from `argv[0]`.

Run `python3 -B launcher_report.py` here to audit the recorded rows. To repeat in a fresh directory with the [Linux prerequisites](baseline.md), use the following commands with `out` set to an empty directory.

```sh
for app in breeze workbook; do
  ZIRAN_SHARE_IMAGE=1 python3 -B instances.py "$app" "$out/shared-launch"
done
unset ZIRAN_SHARE_IMAGE
for app in breeze workbook; do
  python3 -B instances.py "$app" "$out/private-launch"
done
python3 -B launcher_report.py "$out"
```

## Safety and rollback

Default launches use private snapshots. Set `ZIRAN_SHARE_IMAGE=1` only for participating Linux launches of trusted distributable `.zx` files. A regular user-owned file with no group or other write access, 256 KiB through 256 MiB, is eligible. A private cache directory holds an empty `image-locks` file. A kernel lock supplies a lookup hint only. Each launch still creates its own sealed snapshot. The runner pins the indicated object, checks type, owner, name, length and all four seals, then compares every byte against its own snapshot. The checked reader runs on the selected descriptor. Mutable state, providers, document paths and launch configuration remain private. The [first-launch race](#synchronized-first-launches) was subsequently fixed. A miss, restricted procfs, unavailable cache, or descriptor shortage leaves a private launch. The comparison temporarily maps two images, so steady-state savings do not establish a peak or startup win.

Unset the variable to disable new participation. Current mappings survive producer exit. Kernel locks and image references drain with participants. No image is written to the index. Compile `zx-runner/tests/shared_image.c` as C99 on Linux and run the binary in an empty temporary directory. It covers disabled and unsealed launches, byte mismatch, directory permissions, descriptor exhaustion, 2/5/10 readers of a stopped producer, producer death, survivor reuse, file replacement and last close.

## Producer loss with real documents

`python3 -B launch_survivor.py` runs with the updated Linux renderer at SDK `734f523a7`. It opens two real Workbook windows on the same backing object, kills the producer after a verified save, edits the survivor, then opens a third window on the original backing. A fourth window with the variable unset opens on a separate object. After closing both shared readers, the private window edits again. All four independent two-sheet documents passed final readback. The verified A1 values are 101, 215, 321 and 432 in [the receipt](results/launch-survivor.json).

An earlier overlapping run alongside another Workbook campaign failed the initial backing equality check before the forced exit. The two applications launched correctly but did not converge. Exact cause was not captured. This was measured before the atomic publication change. The isolated test passed once the other campaign ended. Keep the experiment opt-in.

Runner `4a1f46e` also passed 100 successful and 100 mismatched consumer selections in one process, both optimized and with address and undefined-behavior sanitizers. Descriptor and task counts stayed constant and no temporary image mapping remained after each iteration. These are descriptor lifecycle tests. They do not cover long-term editor allocations.

## Synchronized first launches

A process could observe no reader and be preempted before publishing its own descriptor. This explains how a split can occur. The original overlapping app run did not capture the exact schedule. To separate this race from other workloads, `zx-runner/tests/shared_image_race.c` prepares independently sealed images and different descriptor numbers, waits for every child to be ready, then releases all children together. Each child keeps its result live until all identities have been collected. Each group starts with the preceding group gone.

| Simultaneous starters | Split groups before | After, optimized | After, ASan and UBSan |
| ---: | ---: | ---: | ---: |
| 2 | 2/30 | 0/30 | 0/30 |
| 5 | 3/30 | 0/30 | 0/30 |
| 10 | 6/30 | 0/30 | 0/30 |

The original run produced twelve extra copies in eleven groups. Runner `781cea8` makes the first offer with a nonblocking write lock extending from the descriptor offset to the end of the slot. Every such offer overlaps. Its descriptor already exists when the lock becomes visible. The winner immediately changes to a read lock. A follower can use either lock type and verifies the pinned object without holding an exclusive lock. No process waits for another to wake. The 100-cycle test passed again in both configurations. A vanished or inaccessible peer still permits private operation.
