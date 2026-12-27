# Shovey 0.7.1 with locked packages on Linux

On 27 December 2026, Ziran won seven of seven rendered pairs. The median time from launch to exit was 1,203.174 ms for Ziran versus 1,403.615 ms for stock LÖVE 11.5 with LuaJIT, a ratio of 1.167×. The 2× target would require 701.808 ms at this reference time. All 14 runs won Classic 1 in 51 moves and saved matching checkpoints.

Save writes accounted for the lead. Median time spent writing moves was 9.270 ms for Ziran and 248.539 ms for stock. Subtracting each run’s writes before taking the median leaves 1,193.764 ms versus 1,156.998 ms. Both players saved the same bytes, with different disk synchronization policies.

## Campaign replay

All seven pairs matched the final states of all 176 boards. The separate campaign took 599.247 ms for Ziran versus 307.082 ms for LÖVE. The instrumented run below measures elapsed time in milliseconds. Each row is a separate median. The 25,792 actions averaged 7.51 µs each on Ziran and 1.32 µs on stock, excluding board setup and other phases.

| Phase | Ziran | LÖVE |
| --- | ---: | ---: |
| Board setup | 133.833 | 13.056 |
| Actions | 193.620 | 34.074 |
| Encode | 17.213 | 1.145 |
| Output | 2.136 | 0.372 |
| Other, including startup | 255.485 | 259.369 |
| Total | 602.916 | 310.858 |

## Evidence

[Rendered and campaign samples](https://git.waozi.xyz/ziran/ziran/src/commit/22ecd2fed0ef4fed0e5fa72107a2c28f3367c775/site/assets/shovey-benchmarks-linux.json) · [Phase samples](https://git.waozi.xyz/ziran/ziran/src/commit/22ecd2fed0ef4fed0e5fa72107a2c28f3367c775/site/assets/shovey-phases-linux.json) · [Verification](verification.json) · [Procedure](../../applications/shovey/README.md)

Job `c151ce2f67430d64453394059204688548b0` used an AMD Ryzen 9 9950X with private Xvfb, software GL and ext4 on a shared host with intermittent swap activity. All three snapshots of 8,634 files had SHA-256 `1b9970d650addf5c7360ad5a02d5e55aa2939e2f42f398cd25d4ecba7571e19e`. Verification checked 5,912 artifacts. The largest reaped child reached 1,847,963,648 bytes of resident memory.

Shovey `18e226751f` used its original lock `19921a18ce7b616e5d683728b3b7e032cb0b3ac5dd64bd1d65efe1263a710bf9`, including LÖVE `5b268fc2` and Lua `6244d360`. SDK `1c33548e6` and compiler `ed655a5a` had local changes. The LÖVE checkout revision in the raw report identifies the SDK checkout. The locked provider supplied the player. The [earlier comparison with local SDK links](../omega-20261227/shovey.md) used different packages and had a different stock median. The difference between the two speed ratios cannot be attributed to any single change.

The untimed root-runtime trace entered 91 of 1,047 linked game bodies, 687 of 3,791 dependency bodies and 2 of 31 harness bodies. It counted 3,246,313 compiled calls and zero interpreted calls. These counters exclude native host and provider calls.
