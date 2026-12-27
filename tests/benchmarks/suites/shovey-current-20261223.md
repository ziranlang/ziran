# Shovey Linux comparison on 23 December UTC

The [scored capture](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/shovey-benchmarks-linux.json) began
at 00:37 UTC on 23 December (21:37 on 22 December in Asunción). Shovey 0.6.180
ran on an Intel Core i7-8700 using private Xvfb, software GL and ext4 saves.
The reference was stock LÖVE with LuaJIT 2.1.1737090214.

Across seven alternating pairs, median launch to exit took 1,724.481 ms for
ZX01 AOT and 2,211.406 ms for LÖVE. Ziran was 1.282× as fast. The 2× target
requires at most 1,105.703 ms at this reference time. Median move writes
accounted for 13.748 ms and 345.065 ms respectively. All runs won Classic 1
in 51 moves at cell 226. A separate execution trace counted 3,542,396 compiled
entries and zero interpreted entries in the root runtime.

The 176-level campaign took 1,816.823 ms for Ziran and 438.562 ms for LÖVE.
The [separate phase diagnostic](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/shovey-phases-linux.json)
identifies the scored report by its SHA-256. Each column below is an independent
median across seven runs, in milliseconds.

| Runtime | Setup | Actions | Encode | Print | Other | Total |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| ZX01 AOT | 246.434 | 949.119 | 293.939 | 4.718 | 351.089 | 1,849.674 |
| LÖVE | 21.264 | 68.348 | 18.165 | 0.820 | 332.748 | 443.364 |

`applications/shovey/verify.py` checked both saved reports with `verify_reports`.
This audit did not remeasure the game or inspect the original build directory.
