# ZX01 comparison capture

Captured 2026-12-21T03:58:48.814632+00:00 on omega.

Workload artifact bytes / deterministic gzip-9 bytes follow. These are sizes, not speed scores. Startup sizes and all hashes are in the JSON. Each verified cell passed both variants against an independent Python oracle.

| Contract | c | zx01 | uxn | wasm-node | lua | luajit | jvm | dis |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| hello | 15,976 / 2,160 | 3,192 / 1,843 | 33 / 53 | 432 / 315 | unavailable | 28 / 48 | 457 / 318 | unavailable |
| integer | 16,016 / 2,242 | 5,152 / 2,961 | 103 / 111 | 327 / 299 | unavailable | 1,183 / 489 | 1,484 / 1,004 | unavailable |
| float | 16,016 / 2,253 | 5,172 / 2,981 | unsupported | 457 / 343 | unavailable | 1,183 / 490 | 1,480 / 1,000 | unavailable |
| control | 16,016 / 2,242 | 5,212 / 2,996 | 124 / 122 | 367 / 315 | unavailable | 1,183 / 490 | 1,484 / 1,004 | unavailable |
| calls | 16,040 / 3,029 | 5,272 / 3,025 | 137 / 136 | 397 / 331 | unavailable | 1,183 / 490 | 1,480 / 1,001 | unavailable |
| strings | 16,016 / 2,254 | 5,240 / 3,007 | 122 / 131 | 311 / 284 | unavailable | 1,183 / 490 | 1,484 / 1,001 | unavailable |
| collections | 16,048 / 2,260 | 5,216 / 2,994 | 129 / 125 | 427 / 345 | unavailable | 1,183 / 489 | 1,493 / 1,004 | unavailable |
| io | 16,104 / 2,302 | 5,964 / 3,359 | 90 / 99 | 339 / 299 | unavailable | 1,183 / 490 | 1,475 / 998 | unavailable |
| allocation | 16,120 / 2,444 | 5,652 / 3,204 | unsupported | unsupported | unavailable | 1,183 / 490 | 1,491 / 1,004 | unavailable |
| uxn16 | 16,024 / 2,388 | 3,304 / 1,950 | 163 / 146 | unsupported | unsupported | unsupported | unsupported | unsupported |

| Runtime executable | Bytes | gzip-9 |
| --- | ---: | ---: |
| c native Hello reference | 15,976 | 2,161 |
| zx01 | 934,296 | 427,295 |
| uxn | 35,152 | 13,265 |
| wasm-node | 124,909,296 | 43,685,266 |
| luajit | 16,456 | 2,733 |
| jvm | 14,384 | 2,376 |

Observed condition: Pinned to logical CPU 0 on a loaded Linux host. This was the only scheduled timing suite in the shared SDK build slot. Ordinary services and other projects continued on the host. No idle-machine or global exclusivity claim. Available memory at timing start/end: 11,273 / 10,768 MiB. CPU affinity: [0]. Aggregate PSI and named profiling process state are retained in JSON.

Every timed row has 32 startup and 32 workload processes. Times below include loading, execution, stdout and shutdown. Source constants permit constant folding in every implementation. Peak RSS is child-only Linux KiB; no outliers are removed.

| Contract | Host | Startup median / p95 ms | Workload median / p95 ms | Workload peak RSS median / p95 / max KiB | Launch-inclusive rounds/s median |
| --- | --- | ---: | ---: | ---: | ---: |
| hello | c | 0.710 / 4.302 | 0.761 / 5.514 | 1,344 / 1,364 / 1,412 | not defined |
| hello | zx01 | 1.456 / 4.666 | 1.123 / 4.239 | 2,492 / 2,800 / 2,808 | not defined |
| hello | uxn | 1.107 / 6.112 | 1.027 / 6.117 | 1,350 / 1,412 / 1,412 | not defined |
| hello | wasm-node | 50.430 / 115.738 | 54.703 / 137.767 | 50,424 / 50,456 / 50,472 | not defined |
| hello | luajit | 1.682 / 5.404 | 1.419 / 8.294 | 2,310 / 2,520 / 2,528 | not defined |
| hello | jvm | 52.372 / 100.642 | 61.604 / 129.837 | 38,184 / 38,372 / 38,372 | not defined |
| integer | c | 0.729 / 3.985 | 1.104 / 3.122 | 1,360 / 1,620 / 1,684 | 1,863,407 |
| integer | zx01 | 2.756 / 7.963 | 3.593 / 8.306 | 4,534 / 4,648 / 4,840 | 556,571 |
| integer | uxn | 0.823 / 7.086 | 1.341 / 3.196 | 1,358 / 1,412 / 1,412 | 1,491,370 |
| integer | wasm-node | 47.111 / 105.941 | 48.616 / 139.092 | 50,432 / 50,472 / 50,508 | 41,145 |
| integer | luajit | 1.492 / 8.436 | 1.874 / 4.573 | 2,470 / 2,520 / 2,536 | 1,098,661 |
| integer | jvm | 49.641 / 91.963 | 52.153 / 119.484 | 38,148 / 38,224 / 38,232 | 38,349 |
| float | c | 1.041 / 3.987 | 1.120 / 3.962 | 1,358 / 1,568 / 1,596 | 1,785,627 |
| float | zx01 | 3.661 / 12.196 | 3.583 / 7.812 | 4,540 / 4,644 / 4,816 | 558,146 |
| float | wasm-node | 57.718 / 111.041 | 60.853 / 102.747 | 50,392 / 50,480 / 50,572 | 32,917 |
| float | luajit | 2.936 / 7.093 | 2.205 / 4.391 | 2,470 / 2,536 / 2,552 | 906,995 |
| float | jvm | 53.754 / 140.686 | 60.639 / 104.843 | 38,140 / 38,220 / 39,152 | 32,985 |
| control | c | 1.318 / 4.743 | 0.855 / 4.968 | 1,360 / 1,620 / 1,620 | 2,347,754 |
| control | zx01 | 3.829 / 7.205 | 3.491 / 6.763 | 4,544 / 4,668 / 4,756 | 572,973 |
| control | uxn | 1.253 / 4.570 | 1.540 / 4.189 | 1,350 / 1,412 / 1,412 | 1,298,807 |
| control | wasm-node | 51.303 / 115.363 | 54.182 / 95.620 | 50,456 / 50,472 / 50,488 | 36,916 |
| control | luajit | 1.853 / 6.052 | 2.064 / 8.139 | 2,482 / 2,536 / 2,536 | 969,169 |
| control | jvm | 54.375 / 129.831 | 50.566 / 121.222 | 38,084 / 38,224 / 38,232 | 39,557 |
| calls | c | 1.110 / 3.657 | 1.125 / 4.917 | 1,364 / 1,620 / 1,620 | 1,779,290 |
| calls | zx01 | 2.807 / 5.476 | 111.026 / 212.149 | 4,582 / 4,808 / 4,840 | 18,027 |
| calls | uxn | 1.143 / 3.714 | 20.866 / 41.441 | 1,358 / 1,380 / 1,412 | 96,036 |
| calls | wasm-node | 42.969 / 87.489 | 62.834 / 133.905 | 53,642 / 53,784 / 53,880 | 31,830 |
| calls | luajit | 1.494 / 5.384 | 4.612 / 10.718 | 2,482 / 2,532 / 2,536 | 433,886 |
| calls | jvm | 52.427 / 149.016 | 57.443 / 124.972 | 38,470 / 38,792 / 41,392 | 34,830 |
| strings | c | 0.850 / 4.900 | 1.332 / 3.937 | 1,362 / 1,620 / 1,620 | 1,502,751 |
| strings | zx01 | 2.719 / 7.974 | 5.867 / 13.682 | 4,554 / 4,648 / 4,776 | 342,575 |
| strings | uxn | 0.899 / 3.821 | 1.484 / 7.138 | 1,346 / 1,412 / 1,428 | 1,350,003 |
| strings | wasm-node | 44.661 / 132.773 | 42.212 / 81.927 | 50,400 / 50,472 / 50,472 | 47,412 |
| strings | luajit | 2.434 / 5.844 | 1.828 / 4.964 | 2,490 / 2,524 / 2,532 | 1,093,845 |
| strings | jvm | 61.174 / 122.533 | 50.543 / 95.922 | 38,402 / 40,472 / 40,540 | 39,572 |
| collections | c | 0.635 / 4.450 | 1.650 / 4.592 | 1,364 / 1,620 / 1,620 | 1,211,966 |
| collections | zx01 | 1.985 / 8.156 | 4.100 / 13.909 | 4,540 / 4,632 / 4,648 | 487,848 |
| collections | uxn | 0.848 / 4.189 | 0.902 / 5.096 | 1,364 / 1,412 / 1,412 | 2,218,389 |
| collections | wasm-node | 45.768 / 105.989 | 48.811 / 104.754 | 50,400 / 50,456 / 50,508 | 41,034 |
| collections | luajit | 1.382 / 4.788 | 1.261 / 5.538 | 2,460 / 2,532 / 2,532 | 1,586,681 |
| collections | jvm | 44.767 / 94.957 | 54.458 / 147.200 | 38,152 / 38,232 / 40,340 | 36,809 |
| io | c | 0.764 / 3.086 | 0.866 / 3.723 | 1,360 / 1,620 / 1,620 | not defined |
| io | zx01 | 7.112 / 17.717 | 6.319 / 17.229 | 4,532 / 4,636 / 4,808 | not defined |
| io | uxn | 1.493 / 5.907 | 0.868 / 3.858 | 1,364 / 1,412 / 1,504 | not defined |
| io | wasm-node | 53.839 / 138.140 | 39.219 / 116.166 | 56,460 / 56,600 / 56,600 | not defined |
| io | luajit | 1.814 / 4.466 | 1.566 / 6.907 | 2,492 / 2,520 / 2,536 | not defined |
| io | jvm | 61.505 / 121.137 | 48.422 / 165.288 | 38,586 / 38,788 / 40,280 | not defined |
| allocation | c | 0.769 / 2.677 | 1.028 / 5.040 | 1,364 / 1,620 / 1,684 | 1,946,119 |
| allocation | zx01 | 2.672 / 8.007 | 149.046 / 290.270 | 4,550 / 4,668 / 4,756 | 13,419 |
| allocation | luajit | 1.492 / 4.290 | 6.903 / 10.883 | 2,756 / 2,792 / 2,792 | 289,804 |
| allocation | jvm | 45.019 / 106.221 | 71.189 / 116.116 | 41,268 / 42,256 / 42,288 | 28,105 |
| uxn16 | c | 0.775 / 2.806 | 1.518 / 5.101 | 1,340 / 1,364 / 1,364 | 39,820,926 |
| uxn16 | zx01 | 1.248 / 5.419 | 10.581 / 22.827 | 2,496 / 2,748 / 2,896 | 5,670,701 |
| uxn16 | uxn | 0.894 / 5.501 | 7.003 / 16.963 | 1,364 / 1,412 / 1,428 | 8,568,353 |

Runtime executables exclude shared libraries. Exact ELF closures are separate in JSON; dynamically loaded dependencies and complete installation footprints remain unmeasured. C artifacts are native executables, rather than portable images. LuaJIT uses the explicitly identified installed-library embedding on this machine. Wasm uses V8 through a Node host. All implementations receive source constants; JVM/Lua workload templates retain the full branch structure; Hello has dedicated minimal source in every participant.

Raw process samples and median/nearest-rank p95 are in JSON.

Separate loading and execution-only intervals remain unmeasured here. Saved core, typed, Wasm, UI, Uxn, production and application evidence is indexed with original file hashes and explicit saved/not-rerun freshness labels. No UI parity or general runtime winner is claimed.

| Saved suite | Recorded capture time | Original measurement scope |
| --- | --- | --- |
| [uxn](zx01-uxn.json) | Not recorded in JSON; file date is not a capture timestamp | Original suite contract only; no inferred UI/runtime parity |
| [loading](zx01-current-load.json) | Not recorded in JSON; file date is not a capture timestamp | Original suite contract only; no inferred UI/runtime parity |
| [production](zx01-production.json) | Not recorded in JSON; file date is not a capture timestamp | Original suite contract only; no inferred UI/runtime parity |
| [core](https://git.waozi.xyz/ziran/ziran/src/commit/0d9264aea3b635de4e35a8da72ba0195a4171257/site/assets/core-results.json) | 2026-12-17T19:33:12.006244+00:00 | Saved core clients: fresh-process ZX versus CPython; math reference uses NumPy |
| [typed](typed-frame.json) | Not recorded in JSON; file date is not a capture timestamp | Saved typed before/after cases; not a cross-runtime comparison |
| [wasm](cleverwasm-current-20261217-fixed65.json) | 2026-12-17T01:07:53+00:00 | Saved cleverWASM suite: original warm exports and packaging, 65 matched contracts |
| [ui](gui-current-20261218.json) | 2026-12-18T00:36:46-0300 | Saved actual UI sessions, including counter; no Uxn/JVM/Dis parity |
| [application](shovey-current-20261219-verification.json) | Not recorded in JSON; file date is not a capture timestamp | Saved Shovey verification: 7 rendered win pairs; ZX01 AOT versus stock LOVE/LuaJIT |
| [application_raw](https://git.waozi.xyz/ziran/ziran/src/commit/0d9264aea3b635de4e35a8da72ba0195a4171257/site/assets/shovey-benchmarks-linux.json) | 2026-12-19T08:04:49+00:00 | Original Shovey scored report with raw samples, artifacts and environment |
| [application_phases](https://git.waozi.xyz/ziran/ziran/src/commit/0d9264aea3b635de4e35a8da72ba0195a4171257/site/assets/shovey-phases-linux.json) | 2026-12-19T08:16:57+00:00 | Separate instrumented Shovey campaign phases; not the rendered score |

These saved captures were not rerun or certified against this SDK. Their original raw samples and source/tool hashes define their scope. Selected saved measurements, including real core allocation counters and the application result, are copied into JSON without merging them into the new process comparison.

| Saved core client | ZX median ms | Reference median ms | ZX allocated objects / accounted bytes |
| --- | ---: | ---: | ---: |
| bytes | 10.213 | 7.634 | 5,351 / 634,278 |
| math | 28.509 | 39.282 | 19,602 / 2,210,414 |
| text | 10.728 | 11.709 | 7,055 / 781,896 |

Core process times include imports and shutdown; allocation counters come from a separate instrumented run. The math reference uses NumPy; the other selected references use CPython.

Saved counter native UI: cold-start median 69.787 ms across 4 sessions; peak RSS maximum 131,360 KiB. No equivalent Uxn/JVM/Dis UI was measured.

Saved Shovey rendered win, 7 pairs: ZX01 AOT launch-to-exit median 7,529.470 ms; stock LOVE/LuaJIT 3,260.502 ms. These are the original application results, including startup, rendering, audio, saves and shutdown.

See [contracts and reproduction](../zx01/comparison/README.md).
