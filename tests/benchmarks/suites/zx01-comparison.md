# ZX01 comparison capture

Captured 2026-12-21T03:01:26.866077+00:00 on omega.

Workload artifact bytes / deterministic gzip-9 bytes follow. These are sizes, not speed scores. Startup sizes and all hashes are in the JSON. Each verified cell passed both variants against an independent Python oracle.

| Contract | c | zx01 | uxn | wasm-node | lua | luajit | jvm | dis |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| hello | 15,976 / 2,160 | 4,388 / 2,262 | 33 / 53 | 432 / 315 | unavailable | 28 / 48 | 457 / 318 | unavailable |
| integer | 16,016 / 2,242 | 22,476 / 11,663 | 103 / 111 | 327 / 299 | unavailable | 1,183 / 489 | 1,484 / 1,004 | unavailable |
| float | 16,016 / 2,253 | 22,476 / 11,667 | unsupported | 457 / 343 | unavailable | 1,183 / 490 | 1,480 / 1,000 | unavailable |
| control | 16,016 / 2,242 | 22,480 / 11,667 | 124 / 122 | 367 / 315 | unavailable | 1,183 / 490 | 1,484 / 1,004 | unavailable |
| calls | 16,040 / 3,029 | 22,472 / 11,662 | 137 / 136 | 397 / 331 | unavailable | 1,183 / 490 | 1,480 / 1,001 | unavailable |
| strings | 16,016 / 2,254 | 22,480 / 11,663 | 122 / 131 | 311 / 284 | unavailable | 1,183 / 490 | 1,484 / 1,001 | unavailable |
| collections | 16,048 / 2,260 | 22,484 / 11,665 | 129 / 125 | 427 / 345 | unavailable | 1,183 / 489 | 1,493 / 1,004 | unavailable |
| io | 16,104 / 2,302 | 22,472 / 11,661 | 90 / 99 | 339 / 299 | unavailable | 1,183 / 490 | 1,475 / 998 | unavailable |
| allocation | 16,120 / 2,444 | 22,480 / 11,660 | unsupported | unsupported | unavailable | 1,183 / 490 | 1,491 / 1,004 | unavailable |
| uxn16 | 16,024 / 2,388 | 4,408 / 2,353 | 163 / 146 | unsupported | unsupported | unsupported | unsupported | unsupported |

| Runtime executable | Bytes | gzip-9 |
| --- | ---: | ---: |
| c native Hello reference | 15,976 | 2,161 |
| zx01 | 934,296 | 427,295 |
| uxn | 35,152 | 13,265 |
| wasm-node | 124,909,296 | 43,685,266 |
| luajit | 16,456 | 2,733 |
| jvm | 14,384 | 2,376 |

Observed condition: CPU 0 reserved against coordinated timed/profiling work, with ordinary mining and service load continuing. CPU 16 is its SMT sibling. Photos functional checks, Harmony backend-only install and Breeze release reproduction activity are allowed concurrently. This is a loaded shared host; there is no idle-machine or global exclusivity claim. No other work was stopped. Available memory at timing start/end: 11,498 / 11,530 MiB. CPU affinity: [0]. Aggregate PSI and named profiling process state are retained in JSON.

Every timed row has 32 startup and 32 workload processes. Times below include loading, execution, stdout and shutdown. Source constants permit constant folding in every implementation. Peak RSS is child-only Linux KiB; no outliers are removed.

| Contract | Host | Startup median / p95 ms | Workload median / p95 ms | Workload peak RSS median / p95 / max KiB | Launch-inclusive rounds/s median |
| --- | --- | ---: | ---: | ---: | ---: |
| hello | c | 0.505 / 2.666 | 0.564 / 2.349 | 1,348 / 1,364 / 1,412 | not defined |
| hello | zx01 | 0.799 / 2.490 | 0.892 / 3.118 | 2,610 / 2,868 / 2,876 | not defined |
| hello | uxn | 0.551 / 3.101 | 0.526 / 3.797 | 1,352 / 1,412 / 1,428 | not defined |
| hello | wasm-node | 30.523 / 55.881 | 32.855 / 84.538 | 50,412 / 50,480 / 50,552 | not defined |
| hello | luajit | 0.855 / 4.135 | 0.896 / 3.786 | 2,292 / 2,492 / 2,512 | not defined |
| hello | jvm | 31.421 / 56.212 | 39.534 / 87.673 | 38,198 / 39,196 / 47,252 | not defined |
| integer | c | 0.552 / 4.182 | 0.499 / 3.040 | 1,354 / 1,620 / 1,620 | 4,016,422 |
| integer | zx01 | 2.987 / 7.618 | 3.031 / 9.136 | 4,610 / 4,716 / 4,752 | 660,014 |
| integer | uxn | 0.560 / 3.402 | 0.631 / 2.565 | 1,350 / 1,380 / 1,412 | 3,180,332 |
| integer | wasm-node | 31.866 / 68.178 | 34.873 / 74.481 | 50,392 / 50,472 / 50,516 | 57,369 |
| integer | luajit | 1.199 / 3.621 | 1.216 / 4.404 | 2,460 / 2,532 / 2,592 | 1,645,050 |
| integer | jvm | 36.760 / 70.123 | 36.912 / 69.380 | 38,160 / 39,256 / 40,272 | 54,185 |
| float | c | 0.533 / 2.455 | 0.602 / 2.595 | 1,368 / 1,620 / 1,620 | 3,324,170 |
| float | zx01 | 2.952 / 6.738 | 2.691 / 7.315 | 4,610 / 4,756 / 4,836 | 743,479 |
| float | wasm-node | 30.887 / 77.328 | 32.225 / 76.117 | 50,412 / 50,472 / 50,472 | 62,063 |
| float | luajit | 1.367 / 4.815 | 1.031 / 3.493 | 2,472 / 2,520 / 2,520 | 1,941,029 |
| float | jvm | 35.395 / 70.641 | 35.660 / 71.376 | 38,150 / 39,276 / 40,280 | 56,110 |
| control | c | 0.502 / 2.879 | 0.527 / 3.652 | 1,354 / 1,620 / 1,620 | 3,799,914 |
| control | zx01 | 2.356 / 6.083 | 3.158 / 7.886 | 4,590 / 4,744 / 4,808 | 637,625 |
| control | uxn | 0.616 / 2.704 | 0.647 / 3.217 | 1,366 / 1,412 / 1,412 | 3,093,882 |
| control | wasm-node | 32.726 / 65.359 | 33.945 / 54.358 | 50,418 / 50,480 / 50,508 | 59,021 |
| control | luajit | 1.115 / 4.600 | 1.062 / 4.217 | 2,456 / 2,520 / 2,536 | 1,886,964 |
| control | jvm | 35.271 / 79.884 | 40.017 / 85.037 | 38,144 / 40,104 / 43,240 | 50,082 |
| calls | c | 0.676 / 2.940 | 1.133 / 4.244 | 1,358 / 1,620 / 1,620 | 1,765,239 |
| calls | zx01 | 2.716 / 9.497 | 78.578 / 137.036 | 4,632 / 4,768 / 4,796 | 25,468 |
| calls | uxn | 0.565 / 2.890 | 14.844 / 25.674 | 1,356 / 1,412 / 1,412 | 134,768 |
| calls | wasm-node | 33.552 / 82.865 | 34.034 / 77.365 | 53,736 / 53,800 / 53,808 | 58,764 |
| calls | luajit | 1.265 / 4.775 | 3.710 / 8.039 | 2,482 / 2,532 / 2,536 | 539,096 |
| calls | jvm | 41.970 / 62.647 | 37.321 / 75.869 | 38,462 / 40,540 / 40,552 | 53,620 |
| strings | c | 0.555 / 2.814 | 0.579 / 2.689 | 1,514 / 1,620 / 1,684 | 3,461,844 |
| strings | zx01 | 2.096 / 6.015 | 6.105 / 13.390 | 4,622 / 4,748 / 4,796 | 327,690 |
| strings | uxn | 0.670 / 2.368 | 1.944 / 4.145 | 1,348 / 1,380 / 1,412 | 1,030,720 |
| strings | wasm-node | 31.410 / 54.325 | 36.821 / 60.189 | 50,432 / 50,488 / 50,572 | 54,318 |
| strings | luajit | 1.101 / 3.195 | 1.357 / 4.000 | 2,460 / 2,520 / 2,532 | 1,474,776 |
| strings | jvm | 40.007 / 64.605 | 42.304 / 69.611 | 38,420 / 40,604 / 42,524 | 47,280 |
| collections | c | 0.493 / 1.853 | 0.613 / 2.805 | 1,356 / 1,604 / 1,620 | 3,265,154 |
| collections | zx01 | 2.300 / 5.289 | 3.473 / 6.347 | 4,612 / 4,744 / 4,748 | 576,458 |
| collections | uxn | 0.544 / 2.265 | 0.767 / 3.383 | 1,348 / 1,380 / 1,412 | 2,608,953 |
| collections | wasm-node | 32.580 / 62.744 | 35.049 / 56.300 | 50,456 / 50,480 / 50,508 | 57,121 |
| collections | luajit | 0.976 / 4.043 | 1.056 / 3.530 | 2,476 / 2,532 / 2,592 | 1,893,405 |
| collections | jvm | 34.025 / 59.893 | 38.446 / 62.894 | 38,152 / 39,268 / 39,268 | 52,021 |
| io | c | 0.768 / 3.206 | 0.554 / 3.072 | 1,354 / 1,620 / 1,684 | not defined |
| io | zx01 | 5.885 / 13.284 | 5.378 / 11.205 | 4,628 / 4,788 / 4,852 | not defined |
| io | uxn | 0.702 / 3.231 | 0.668 / 3.103 | 1,368 / 1,412 / 1,412 | not defined |
| io | wasm-node | 33.979 / 71.964 | 34.845 / 66.136 | 56,352 / 56,600 / 56,616 | not defined |
| io | luajit | 1.296 / 4.847 | 1.275 / 3.997 | 2,466 / 2,520 / 2,524 | not defined |
| io | jvm | 39.076 / 82.887 | 39.531 / 89.764 | 38,550 / 40,488 / 42,264 | not defined |
| allocation | c | 0.545 / 2.366 | 0.806 / 2.873 | 1,362 / 1,620 / 1,620 | 2,482,410 |
| allocation | zx01 | 2.692 / 5.718 | 94.519 / 211.261 | 4,608 / 4,772 / 4,800 | 21,168 |
| allocation | luajit | 1.804 / 4.206 | 4.549 / 11.593 | 2,716 / 2,776 / 2,788 | 440,394 |
| allocation | jvm | 35.377 / 57.483 | 45.000 / 90.873 | 41,220 / 44,256 / 45,592 | 44,446 |
| uxn16 | c | 0.476 / 2.686 | 0.557 / 2.318 | 1,328 / 1,368 / 1,412 | 107,787,909 |
| uxn16 | zx01 | 0.786 / 2.514 | 7.121 / 12.435 | 2,586 / 2,864 / 2,936 | 8,426,288 |
| uxn16 | uxn | 0.543 / 2.271 | 4.975 / 10.928 | 1,364 / 1,412 / 1,500 | 12,067,480 |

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
