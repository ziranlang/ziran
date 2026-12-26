# Shovey on Omega, 26 December 2026

The [rendered comparison](shovey-benchmarks-linux.json) measured **1.188696×** on Linux. Over seven alternating pairs, ZX took 1,384.721 ms and stock LÖVE 11.5 with LuaJIT took 1,646.013 ms from launch to exit. ZX was 15.87% quicker by elapsed time. The 1.2× threshold required at most 1,371.6775 ms at this stock median. The shared 2× goal required at most 823.0065 ms. Both remain open.

The [earlier run](../../../../site/assets/shovey-benchmarks-linux.json) had a higher ratio of 1.282360× on Alpha, an Intel Core i7-8700. These measurements used a Ryzen 9 9950X, different game and SDK inputs, and a different stock installation. The ratios describe the respective pairs. The difference cannot isolate the effect of a code change.

The [verification](shovey-verification.json) covered 5,909 artifacts and passed again on the retained build before cleanup. The score includes every sample, including the 3,017.243 ms LÖVE launch. All 14 rendered runs solved Classic 1 in 51 moves at cell 226. Every campaign replay matched all 176 boards. A separate CPU profile had 507 overruns for 164 samples and cannot identify the cause of the performance gap.

## Rendered run

Values are medians across the seven runs per side. The footprint is a single size per build. The software renderer used a private Xvfb display. Frame intervals do not represent a physical display refresh rate.

| Measurement | Unit | ZX | Stock LÖVE |
| --- | --- | ---: | ---: |
| Launch to exit | ms | 1,384.721 | 1,646.013 |
| Process CPU time | ms | 1,822.15 | 1,412.063 |
| First draw | ms | 241.032 | 232.051 |
| Entry evaluation | ms | 8.691 | 47.56 |
| Game loading | ms | 0.033 | 0.002 |
| Campaign loading | ms | 0.968 | 0.575 |
| Campaign JSON | ms | 0 | 0 |
| Sprite atlas | ms | 47.621 | 73.488 |
| Atlas JSON | ms | 0 | 0 |
| Atlas images | ms | 47.348 | 73.407 |
| Level solve | ms | 421.763 | 693.515 |
| Move frame · median | ms | 7.241 | 10.772 |
| Move handling · median | ms | 0.705 | 0.085 |
| Checkpoint encoding · median | ms | 0.035 | 0.005 |
| Board reload · median | ms | 0 | 0 |
| Save writes · median | ms | 0.18 | 5.053 |
| Move drawing · median | ms | 3.957 | 2.293 |
| Frame interval median | ms | 6.078 | 4.52 |
| Frame interval p95 | ms | 13.079 | 16.571 |
| Update · median | ms | 0.065 | 0.093 |
| Update · p95 | ms | 0.942 | 10.533 |
| Draw · median | ms | 3.706 | 1.931 |
| Draw · p95 | ms | 4.825 | 2.798 |
| Jank frames | percent | 1.6304 | 2.7174 |
| Peak RSS | bytes | 261,971,968 | 282,791,936 |
| Benchmark footprint | bytes | 46,162,928 | 30,086,523 |

## Separate campaign and phases

The campaign replay took 604.673 ms on ZX versus 333.615 ms on stock. The [instrumented phase run](shovey-phases-linux.json) uses a different harness. Its total is the median of the measured totals. Individual phase medians need not add to that number.

| Phase | ZX ms | Stock LÖVE ms |
| --- | ---: | ---: |
| Setup | 136.031 | 15.676 |
| Actions | 197.552 | 39.925 |
| Encode | 20.178 | 1.263 |
| Print | 3.961 | 0.450 |
| Other | 275.963 | 310.295 |
| Total | 628.838 | 369.386 |

## Execution and capture

The separate execution check entered 90 of 1,044 linked game bodies, 681 of 3,782 dependency bodies and 2 of 31 harness bodies through root runtime closures. It recorded 196, 3,223,877 and 2 compiled entries respectively and zero interpreted entries. These counters exclude unentered bodies and native host or provider calls.

[Shovey](https://git.waozi.xyz/waozi/shovey/commit/ca172fe4816a33dd2ff4a6dabf10c86a621f07a0) ran on the modified SDK at `bd7f2325b` with compiler `6e951c7`. The [capture](../../applications/shovey/README.md) ran from 23:42:35 to 23:48:28 UTC in managed command `8a0ca8ede5f658858b2422e4442a2dfb1366`. The input manifest SHA-256 was `99588590a4afd42c6ea5f04524f262c0a6d413b7345ac73135f11ea16adb1d8c` before measurement, after scoring and after the phase run. Independent verification `1485d74dc89d281ba1f15a46a3ec2b85dc38` produced an identical receipt. Report and phase digests are in that receipt. The historical three-way CPU replay remains a [separate experiment](inventory.md).
