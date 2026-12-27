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

## Balanced Breeze measurements

`python3 -B launch_pairs.py results/breeze-launch.jsonl` audits the raw ledger. To repeat, run `python3 -B launch_pairs.py NEW.jsonl breeze 5 12` then audit that new file. Six pairs start with each arm, shuffled with seed 28467. Each fresh process opens its own profile on a private X server. A first visible nonblank frame is followed by 1.6 seconds of settling. Cache state is uncontrolled and the host is shared. The sampler walks unique process trees roughly every 50 ms from launch until the final checkpoint. Sampled peaks can miss short allocations. They exclude Xvfb and GPU memory. No helper remained at any checkpoint. Only zero-offset read-only, non-executable image mappings qualified. Bootstrap intervals use 10,000 paired resamples and seed 28467.

| Windows | Private PSS KiB | Shared PSS KiB | Median paired saving KiB | 95% interval KiB | Sampled peak saving KiB |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 177487.5 | 178403.5 | −1375 | −2250 to 453 | −325.5 |
| 2 | 351816 | 331775.5 | 20374 | 19092 to 21449.5 | 19067 |
| 5 | 893004.5 | 803548 | 88662.5 | 85200 to 91708 | 86893.5 |

All 12 pairs saved memory at two and five windows. The five-window minimum saving was 79,690 KiB. Image PSS alone fell from 106,480 to 21,295 KiB, including kernel rounding. One-window private memory increased by a paired median of 30 KiB with a wide interval from a 354 KiB saving to a 1,708 KiB increase. The median is below the proposed 256 KiB ceiling but the experiment does not bound the overhead that tightly.

Across 60 launches per arm, first-frame median was 664.32 ms private and 656.98 ms shared. The corresponding p95 was 866.22 and 764.66 ms. One shared third launch took 35,081 ms during an automatic rebuild with the same resulting renderer hash. It remains in the results. Five-window CPU had a paired median saving of 87.5 ticks with a 95% interval from −25 to 126. The slow run used 3,955 additional ticks. These are warm-cache desktop observations with concurrent checkout activity. Do not infer a speedup or a production tail bound.

Every pair required identical application, compiler and renderer hashes across both arms. Compiler `a4b797e0` and the app were fixed. The two early pairs with UI `7a2dac7b` predate atomic publication and saved a median 86,877 KiB at five windows. One with `19928f3b` saved 84,282 KiB. Nine with `85ab51b4` saved a median 88,860 KiB. The latter ten include the atomic fix. Three attempts with build changes were rejected and retried in the original order. `results/breeze-launch-interrupted.jsonl` preserves a separate stopped campaign with compiler drift. None of it enters the table.

## Standalone Workbook and rollout decision

`python3 -B launch_pairs.py results/workbook-launch.jsonl` audits twelve balanced pairs with two windows. Run `python3 -B launch_pairs.py NEW.jsonl workbook 2 12` to repeat. Every accepted arm generated two independent 4,097-row sheets and checked both sheets after saving and again after close. All 48 accepted documents passed. The renderer matched within each pair. Eight pairs ran with `85ab51b4`, one with `b2451047` and three with `3439b463`. The compiler and application stayed fixed. Pair 8 retried after build drift. Pair 9 stopped before the first frame when the SDK build detected edits to `tree.c` and `view.c` during compilation. After rebuilding successfully we used `--resume` to rerun that rejected pair and finish in the original order. Both rejections remain in the ledger.

| Windows | Private PSS KiB | Shared PSS KiB | Median paired saving KiB | 95% interval KiB | Sampled peak saving KiB |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 112858.5 | 113367.5 | −219 | −1022 to 244.5 | 57 |
| 2 | 208143 | 207401.5 | 421.5 | −757.5 to 3158.5 | 1558.5 |

Two-window image PSS always fell from 1,392 to 696 KiB. Whole-process PSS increased by up to 5,676 KiB in one pair. The net gain is inconclusive. Single-window private memory increased by a paired median of 106 KiB. Across 24 launches per arm the first nonblank frame median changed from 354.53 to 353.93 ms and p95 from 496.98 to 457.99 ms. Edit through observed save replacement changed from 345.34 to 335.44 ms median and 365.77 to 346.15 ms p95. This includes key injection and polling. Tail observations are exploratory.

On the last build `python3 -B launch_cold.py` released five waiting processes together, each with its own private display and profile. [All five](results/launch-cold.json) mapped one image, saved distinct values and passed post-close readback. The [producer loss and rollback rerun](results/launch-survivor-atomic.json) also passed with atomic publication.

Keep Linux exchange opt-in. Breeze benefits materially, while Workbook fails the net memory gate. The header validation record in `zx-runner/src/platform/image_file.h` and the installed artifact integrity check in `zx-runner/src/zx/apps.c` do not classify a user-owned file as distributable. Size alone cannot make that decision. Unknown or sensitive programs should stay private. No cross-image benefit, platform expansion, release or installation is implied. The separate native resource optimization remains independent of this setting.

## Launch input and sampler checks

For new Workbook comparisons `launch_pairs.py` fingerprints the native spreadsheet library in every live process after sampling. All accepted arms must use one provider, including resumed runs. An interrupted older Workbook campaign without these fingerprints needs a fresh ledger. Historical runs remain readable and are labeled separately. Each edit keeps the old file open through replacement to prevent inode reuse. The sampler now propagates errors to the trial driver and rejects swap observed in helpers as well as editors between checkpoints. This cannot exclude swap between samples.

`python3 -B launch_pairs_test.py` exercises provider changes, invalid memory or latency readings and helper swap. Replaying the two historical ledgers reproduced the two-window Workbook and five-window Breeze results above. The Workbook pair remains below the deployment threshold. Breeze alone cannot establish privacy eligibility or a gain for the editor pair.

## Resource exhaustion and private index

Runner `fdc2f78` extends `tests/shared_image.c`. With a live publisher, the test limits available descriptors to zero, one, two and three in turn. Every failed lookup leaves the original sealed descriptor usable, retains no index or extra descriptor, and returns to the starting descriptor count. Four available slots allow reuse again. A group-readable index, a second hard link and a symbolic link each prevent adoption. Restoring the private, empty, single-link index permits reuse of the same producer. Both optimized and ASan/UBSan builds passed these checks together with the 100 reuse and mismatch cycles, stalled producer, peer death and replacement tests. The default remains private.

## Current Workbook image limit

For the [compact undo builds](results/compact-grants.json), standalone `workbook.zx` is 682,252 bytes. On Omega's 4,096-byte pages it occupies at most 167 base pages, or 668 KiB. With two standalone launches that is the upper bound on the redundant image pages removable by same-file reuse. The embedded guest is 642,328 bytes with a different digest. A standalone launch plus Werkzeug has no duplicate of this complete image for the Linux launcher to reuse. This is an image-only calculation. It neither estimates total process PSS nor counts any decoded state, chart resources or undo buffers as shared.


## Sampled peak correction and allocation failures

The paired report now takes the largest observed combined PSS across the background sampler, each settled checkpoint and each individual pre-frame peak through the requested population. It never sums independent process maxima. The peak remains a sampled lower bound. A pre-frame observation of swap in any helper now stops the run, including before the first background sample.

Replaying the original 12 pairs for each application raised five recorded Breeze peaks and no Workbook peaks. The Breeze table above uses the corrected results. The raw ledgers are unchanged. The two-window Workbook peak saving was 1,558.5 KiB with a 95% interval from −728.5 to 2,873 KiB and a worst increase of 7,750 KiB. Idle savings and the decision to keep sharing opt-in are unchanged.

Runner `a7985d1` injects `ENOMEM` into each of the two temporary comparison mappings in turn. In both cases the original sealed descriptor remained readable. Each attempt released the index, extra descriptors and the other comparison mapping. The next launch reused the live producer. The optimized test and ASan/UBSan test passed. Leak detection was off for the sanitizer run. A separate `zx-runtime` reader check at `fce9087` distinguished 122 retired numbers from 583 damaged images.
