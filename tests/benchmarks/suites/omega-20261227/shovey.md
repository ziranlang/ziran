# Shovey on Linux with the current SDK, 27 December 2026

ZX won all seven rendered pairs with a **1.895737×** ratio of medians. It took 912.128 ms from launch to exit against 1,729.155 ms on stock LÖVE 11.5 with LuaJIT. The 2× target at this stock median is 864.5775 ms. ZX would need to save another 47.5505 ms, or 5.21% of its current time.

This result requires the four local SDK modules described below. **The unchanged locked build failed** on its first launch. The SDK's Lua frontend emitted `love.denseTable` and the installed LÖVE provider at `5b268fc2` did not register it. The failed attempt (`6b88e84d316421adf47e4c5b4d40b0a7abdf`) supplied no timings. The app manifest and lock stayed byte-identical. The temporary links were removed and the game checkout was clean after verification.

[Raw timings](shovey-benchmarks-linux.json) · [Campaign phases](shovey-phases-linux.json) · [Verification](shovey-verification.json) · [Earlier Omega measurement](../omega-20261226/shovey.md)

## Rendered game

All 14 launches solved Classic 1 in 51 moves, reached cell 226 and produced the same checkpoint and frame counts. The previous Omega run was 1.189×. Both game and SDK inputs changed, along with host load. Each column below compares medians. Percent changes are relative to each player's earlier time or size. A dash means the earlier value was zero. Footprint is a single measurement per build.

| Measurement | Unit | ZX | Stock | ZX change | Stock change |
| --- | --- | ---: | ---: | ---: | ---: |
| Launch to exit | ms | 912.128 | 1,729.155 | -34.13% | +5.05% |
| Process CPU time | ms | 891.289 | 1,254.718 | -51.09% | -11.14% |
| First draw | ms | 246.045 | 219.233 | +2.08% | -5.52% |
| Entry evaluation | ms | 8.832 | 46.553 | +1.62% | -2.12% |
| Game loading | ms | 0.032 | 0.002 | -3.03% | +0.00% |
| Campaign loading | ms | 0.951 | 0.514 | -1.76% | -10.61% |
| Campaign JSON | ms | 0 | 0 | — | — |
| Sprite atlas | ms | 50.178 | 77.342 | +5.37% | +5.24% |
| Atlas JSON | ms | 0 | 0 | — | — |
| Atlas images | ms | 49.79 | 77.252 | +5.16% | +5.24% |
| Level solve | ms | 126.523 | 777.362 | -70.00% | +12.09% |
| Move frame · median | ms | 1.439 | 14.898 | -80.13% | +38.30% |
| Move handling · median | ms | 0.586 | 0.084 | -16.88% | -1.18% |
| Checkpoint encoding · median | ms | 0.03 | 0.005 | -14.29% | +0.00% |
| Board reload · median | ms | 0 | 0 | — | — |
| Save writes · median | ms | 0.134 | 10.586 | -25.56% | +109.50% |
| Move drawing · median | ms | 0.247 | 2.224 | -93.76% | -3.01% |
| Frame interval median | ms | 1.152 | 3.7605 | -81.05% | -16.80% |
| Frame interval p95 | ms | 12.334 | 17.328 | -5.70% | +4.57% |
| Update · median | ms | 0.077 | 0.087 | +18.46% | -6.45% |
| Update · p95 | ms | 0.615 | 11.714 | -34.71% | +11.21% |
| Draw · median | ms | 0.227 | 1.942 | -93.87% | +0.57% |
| Draw · p95 | ms | 0.433 | 2.626 | -91.03% | -6.15% |
| Jank frames | percent | 1.6304 | 2.7174 | +0.00% | +0.00% |
| Peak RSS | bytes | 268,902,400 | 290,902,016 | +2.65% | +2.87% |
| Benchmark footprint | bytes | 46,298,928 | 30,146,524 | +0.29% | +0.20% |

The median draw fell from 3.706 ms to 0.227 ms on ZX. The stock draw was 1.942 ms. Save writes also contributed to the total gap. Subtracting each run's measured move writes and then taking medians leaves 896.964 ms for ZX and 1,182.373 ms for stock. This subtraction describes the traces and cannot simulate a game without writes. First draw still took 26.812 ms longer on ZX. Move handling and encoding also remained slower.

## All 176 boards

Every final board matched across the seven alternating pairs. ZX took **592.836 ms** versus **308.273 ms** on stock for the separate campaign, 92.31% longer. The following diagnostics come from an independently instrumented campaign. Medians of individual phases need not sum to the median total.

| Phase | ZX ms | Stock ms | ZX minus stock ms |
| --- | ---: | ---: | ---: |
| Setup | 135.973 | 13.497 | +122.476 |
| Actions | 188.321 | 33.335 | +154.986 |
| Encode | 17.411 | 1.201 | +16.211 |
| Print | 1.936 | 0.373 | +1.564 |
| Other | 249.486 | 263.588 | -14.102 |
| Total | 591.125 | 311.334 | +279.791 |

Actions and setup were the largest deficits. The separate execution profile entered 91 of 1,047 linked game bodies, 688 of 3,791 dependency bodies and 2 of 31 harness bodies. The root runtime recorded 197, 3,244,444 and 2 compiled entries respectively, with zero interpreted entries. These counters exclude unentered bodies and native host or provider calls. The CPU profile had 493 overruns for 162 samples, too many for reliable attribution.

## Reproduction and checks

The [full capture](../../applications/shovey/README.md) ran from 15:55:36 to 15:58:24 UTC on Omega, a shared Ryzen 9 9950X host with software GL and a private Xvfb display. It used [Shovey 5e80215](https://git.waozi.xyz/waozi/shovey/commit/5e802151536e570ea92a16d0ae5faef9a1cf3546), the modified [SDK 2ff28eb](https://git.waozi.xyz/ziran/ziran/commit/2ff28eb2b94afaeaf1882287296bbc2db2d8ac59) and compiler `0c2993c`. The largest reaped child peaked at 1,849,626,624 bytes. A separate low-priority analysis ran for 3.3 seconds during preparation of the phase build, after scoring and before phase measurement.

The managed command `40a9a9d2fbde39998e603d36b2e4e607ac6c` used temporary development links in `ziran.local.toml` to [love](https://git.waozi.xyz/ziran/love/commit/e10a123be2c3fa2a3dc8e08dc4f479670b477f69), [lua](https://git.waozi.xyz/ziran/lua/commit/0c936077426ea0f0febb742b6c7f4cfabe75a718), [zip](https://git.waozi.xyz/ziran/zip/commit/d88070e74b0a7d93392b9c2920e5053fd46f3e78) and [crypto](https://git.waozi.xyz/ziran/crypto/commit/640eba5ffd46459993836a4ca0f63a45fb6222be) in that order. The same links applied to the production and instrumented ZX builds and the shared stock bridge. Other packages retained the installed lock.

The input manifest SHA-256 was `59b0ad8aea1263b584eba29a790b7d820bf3e6d3789a02ac82823e4caa8267a0` before capture, after scoring and after phases. All 2,021 files present in each of the canonical and retained package caches matched the lock. An independent verification (`fa79f90f4a7fb433cd3a4049e79925df4680`) rechecked the 5,912 artifacts against the retained build and reproduced the verification receipt byte for byte.
