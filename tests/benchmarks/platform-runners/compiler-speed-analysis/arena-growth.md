# Growing compiler arenas

[Compiler change](https://git.waozi.xyz/ziran/ziran-compiler/commit/b6d9b3d68585e3f7d6562d686ed28d32be19cc71) doubles the 64 KiB block size up to 1 MiB and puts larger requests behind the active block. Small allocations can keep filling that block. On Practice the largest arena held 234,770,240 bytes in both builds. Its capacity fell from 242,286,336 to 238,003,856 bytes. The small allocation fixture used four chunks instead of five, but its capacity increased by 192,144 bytes.

## Full Practice builds

Each row compares eight alternating pairs of fresh compiler processes, excluding the extra metered pair. Time and CPU are milliseconds, peak resident memory is MiB. Wins count lower elapsed time, CPU and memory respectively.

| Series | Median elapsed | Median CPU | Median peak memory | Wins | Maximum elapsed | Maximum CPU | Maximum memory |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [First](arena-practice.json) | 2121.50 → 1926.59 | 1710.77 → 1607.49 | 275.94 → 271.07 | 3/6/8 | 6038.20 → 14630.81 | 2113.35 → 1747.10 | 277.57 → 272.26 |
| [Repeat](arena-practice-repeat.json) | 893.58 → 919.70 | 867.56 → 911.60 | 277.74 → 272.27 | 3/4/8 | 1018.24 → 985.41 | 1016.42 → 984.91 | 278.56 → 273.01 |
| [8 MiB experiment](arena-large.json) | 782.39 → 812.71 | 781.40 → 810.20 | 278.02 → 270.41 | 4/4/8 | 1317.08 → 1051.53 | 1156.31 → 1023.18 | 278.35 → 271.37 |

The 1 MiB cap reduced peak memory in all 16 pairs. The first series saw heavy system pressure. Timing varied and the repeat regressed by 2.9%. The 8 MiB experiment increased arena capacity to 244,233,552 bytes and regressed by 3.9% against the original, so it was discarded. No series reached 679.836 ms. [Breeze](arena-breeze.json) and its [retry](arena-breeze-retry.json) stopped before timing because the in-progress manifest and lockfile disagreed.

## Checks

Use `type-layout.py` with `freeze(mode, 'src/compiler/core/arena.c')` for each production link. The `header` field records that file's digest. Run `fixtures` and the app modes with `--shared-packages`. Each build starts with an empty compiler cache and disabled C99 caching. The harness checks inputs, package content, images and compiler identities. Practice compiled from app.tsx with its resolved dependencies into ZX. No native host or individual module counts were measured. All 36 images from the first two series passed inspection and matched byte for byte. All [46 cases](arena-fixtures.json) passed on both links.
