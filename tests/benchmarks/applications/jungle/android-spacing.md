# Picture books on Moto after the spacing change

Picture books opened 147.8 ms slower and returning to the shelf took
259.6 ms less. The median shared walk increased 9.4%. Individual samples
varied widely, especially the first forward page turn.

The [current run](android-spacing.json) used the [Android walk](README.md)
on a Moto e6 play at 720 × 1560 in portrait. The comparison is with
[the previous welcome build](android-welcome.json), Jungle `bfcb4a4`, SDK
`91b204fd` and compiler `3fde6ec2`. Both runs used native ARMv7 AOT and the
same lock file. Jungle, the SDK, compiler and local edits changed, so timing
differences cannot be assigned to any one of them. See also the separate
[Linux reading and drawing results](linux-spacing.md).

## Measurements

Each action measures milliseconds to the first committed frame including
ADB injection. The shared total sums 11 actions in each session starting
at Picture books. Startup is separate. Its median rose from 729 to 772 ms
across five launches after discarding the first.

| Action | Previous median | Three runs | Current median |
|---|---:|---:|---:|
| tap-open-bookshelf | 788.0 | 1076.8, 735.6, 731.5 | 735.6 |
| tap-picture-books | 1156.0 | 1303.8, 1206.0, 1846.3 | 1303.8 |
| tap-wild-animals | 1019.5 | 1072.1, 1007.6, 1189.8 | 1072.1 |
| tap-pause | 834.2 | 972.1, 766.1, 897.0 | 897.0 |
| tap-page2 | 1160.8 | 2520.2, 952.6, 786.0 | 952.6 |
| tap-page1 | 903.5 | 1334.1, 794.3, 1090.4 | 1090.4 |
| back-shelf | 1185.0 | 867.8, 925.4, 1071.0 | 925.4 |
| back-chooser | 962.0 | 1116.9, 915.1, 912.4 | 915.1 |
| tap-stories | 945.7 | 1348.3, 1029.5, 1062.3 | 1062.3 |
| tap-chapters | 912.6 | 997.2, 938.1, 931.6 | 938.1 |
| tap-mowgli-grid | 1267.5 | 1325.4, 1810.6, 1283.0 | 1325.4 |
| swipe-grid | 839.1 | 1025.3, 891.1, 987.8 | 987.8 |
| Shared total | 11018.1 | 13883.2, 11236.4, 12057.6 | 12057.6 |

## Review and reproduction

All 12 screenshots from session one showed the expected destinations. The
six filters fit in two rows above two evenly spaced columns. Wild animals
showed Tiger, Elephant and Tiger again with narration paused. Returning
showed 1/15. The Mowgli grid showed consecutive pairs before and after the
swipe with controls visible. This fixed-size walk does not exercise the
Linux resize failure. No visual failure was observed on these frames.

Build Jungle `51ace57` with `android/build.sh build` and the flags in
`android.py`, setting both `ZIRAN_BUILD_JOBS` and `ZIRAN_ANDROID_JOBS` to 2
and using a fresh APK path. The SDK moved from `68f6b57cc` to `75db20f02`
during the build. Compiler `5764bb6e` stayed clean. The JSON separates
build snapshots from the later checkout state captured by the harness.
The untracked Jungle design directory was outside the packaged assets.

Under the shared device lock, run `android.py --runs 3` with the new APK,
a separate JSON destination and a review directory. Use only the isolated
`xyz.waozi.jungle.test` identity. For each session read VmHWM in KiB with
`run-as` from `/proc/<pid>/status` immediately before the final force-stop.
Exclude the startup-only process. Remove the test package afterwards.

The three walks peaked at 193956, 203064 and 206872 KiB. The temporary
memory probe exited with an error after the report was written when a
redundant cleanup lookup found the process already stopped. All three
session peaks had been recorded and the test package was removed.
