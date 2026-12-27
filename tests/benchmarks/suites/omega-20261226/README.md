# Omega benchmark diagnostics, 26–27 December 2026

All 12 runnable benchmark groups were measured serially. The [input inventory](inventory.md) lists the hosts, baselines and unavailable platforms. The final cleverWASM run crossed local midnight.

**Later results on 27 December** cover [Linux, Android and Wine](../omega-20261227/round-nine.md), [web](../omega-20261227/web.md) and [Shovey with the current SDK](../omega-20261227/shovey.md). The LÖVE results below describe the earlier build. The later build won 93 of 96 workload comparisons.

These pre-d19 measurements used the shared AMD Ryzen 9 9950X Linux host for desktop tests and builds, and a physical Moto e6 play for Android. The folder date uses Asunción local time. The input receipts use UTC. The GUI capture records local time with its offset. The SDK was modified. No release candidate was selected. The measurements are independent of the website and no app locks were changed. The SDK build compiler was byte-identical across Linux LÖVE, CUI and WASM-4. The before and after source manifests matched for each run. All times are milliseconds.

Each row of that table compares two fresh processes or browser visits per pair across four alternating pairs, two warmups and five timed samples per side per pair. The change is the relative difference between the current ZX median and the earlier ZX median. Reference time changes are shown separately. Shared host load, browser changes and SDK changes limit attribution. The percentages describe observations, without significance estimates.

| Group | ZX faster / slower than earlier | ZX faster than current reference | Median ZX time change across rows | Median reference time change across rows |
| --- | ---: | ---: | ---: | ---: |
| [Linux LÖVE](love-linux.json) | 0 / 24 | 3 / 24 | +1554.6% | -42.6% |
| [CUI](cui.json) | 8 / 0 | 5 / 8 | -41.8% | -38.5% |
| [WASM-4](wasm4.json) | 0 / 9 | 0 / 9 | +198.9% | +0.0% |
| [Android LÖVE](love-android.json) | 1 / 23 | 2 / 24 | +263.8% | -0.4% |
| [Web LÖVE](love-web.json) | 6 / 18 | 1 / 24 | +409.2% | -46.6% |
| [Win64 LÖVE under Wine](love-wine.json) | 4 / 20 | 3 / 24 | +182.3% | -35.7% |
| [React Native](react-native.json) | — | 8 / 8 | — | — |
| [Material UI](mui.json) | 0 / 24 | 2 / 30 | +55.1% | -44.7% |

The React Native readback probe and six Material UI showcase cases changed. Their new pairs count toward current wins only. The eight groups above contain 151 paired workloads and 6,040 timed samples.

The [receipts for the first three rows](inputs.json) record the managed commands, load averages, revisions, baseline and output checksums and matching digests of the sorted path-to-hash maps from `page_inputs.py`. Recompute the tables with [compare_workloads.py](../../compare_workloads.py) against the recorded baseline hashes. No original measurement was replaced.

The [cleverWASM comparison](cleverwasm.md) covers all 162 inputs. The two engines produced 159 complete pairs, eight gained and one lost since 17 December. ZX medians fell on 150 of 151 common pairs, but only Fibonacci and CRC32 beat the current JIT.

See the separate [ZX01 comparison](zx01.md) for 59 runtime and workload combinations, including five new measurements. The runtime comparison has its own SDK build and sampling protocol.

The [Shovey Linux report](shovey.md) covers the seven rendered pairs, campaign replay, separate phase measurements and execution counts. See the [input inventory](inventory.md) for host and baseline limitations.

The [GUI capture](gui.md) supplies 51 paired Linux and Chromium measurements across all six apps. Only Counter and Account forms previously had both measurements. First frame improved on both platforms for Counter. For Account forms, Linux first frame and typing latency regressed while click latency improved.

## Linux LÖVE

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-linux.json) measured 2026-12-16. [Raw samples](love-linux.json) measured 2026-12-26T19:39:38+00:00.

LÖVE 11.5 used stock LuaJIT. Both players used llvmpipe. The ZX guest reports a LuaJIT compatibility version, which does not identify its execution engine. The current runner executes the compiled ZX image. This capture does not count native or interpreted entries. The native timer is unchanged by the WebGL-only batching edit. The old numeric-loop median was under one microsecond for 100,000 steps. The ratio is highly sensitive to that small denominator and does not isolate an SDK change.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.000760 | 7.622956 | +1,002,898.1% | 0.115805 | 0.081960 | -29.2% |
| Entity updates | 0.066915 | 10.643141 | +15,805.5% | 0.112550 | 0.061125 | -45.7% |
| Draw order | 0.521156 | 3.475142 | +566.8% | 1.026985 | 0.699474 | -31.9% |
| Dialogue assembly | 0.029690 | 2.302853 | +7,656.3% | 0.040825 | 0.029950 | -26.6% |
| Camera transform | 0.059235 | 17.119237 | +28,800.5% | 0.363739 | 0.196195 | -46.1% |
| Path sampling | 0.085796 | 14.377527 | +16,657.9% | 0.384954 | 0.210715 | -45.3% |
| Rigid bodies | 0.301906 | 0.530691 | +75.8% | 1.169899 | 0.812245 | -30.6% |
| Contact detection | 0.207005 | 0.288506 | +39.4% | 0.350950 | 0.237395 | -32.4% |
| Event dispatch | 0.236371 | 6.245711 | +2,542.3% | 0.469585 | 0.266950 | -43.2% |
| SHA-256 | 0.470191 | 2.646479 | +462.9% | 4.402361 | 2.845550 | -35.4% |
| Base64 | 1.001228 | 3.115646 | +211.2% | 2.714248 | 1.408875 | -48.1% |
| zlib compression | 0.534237 | 1.759701 | +229.4% | 2.063254 | 1.279325 | -38.0% |
| lz4 compression | 0.024400 | 1.282214 | +5,155.0% | 0.088010 | 0.067540 | -23.3% |
| Packet encoding | 0.118210 | 6.963438 | +5,790.7% | 0.456879 | 0.229975 | -49.7% |
| Save and reload | 0.237591 | 1.210099 | +409.3% | 58.214509 | 9.998449 | -82.8% |
| PCM samples | 0.020285 | 23.353222 | +115,025.6% | 0.028990 | 0.018620 | -35.8% |
| Pixel shading | 0.226280 | 34.740426 | +15,252.8% | 0.319555 | 0.226840 | -29.0% |
| Image copying | 0.318571 | 1.480800 | +364.8% | 0.432275 | 0.250155 | -42.1% |
| PNG round trip | 0.100446 | 4.025443 | +3,907.6% | 0.479844 | 0.264075 | -45.0% |
| Pixel callbacks | 0.045925 | 61.897770 | +134,680.1% | 0.105555 | 0.068910 | -34.7% |
| Tiled geometry | 0.502766 | 1.736596 | +245.4% | 1.176434 | 0.598710 | -49.1% |
| Sprite draws | 0.490806 | 1.675580 | +241.4% | 1.529109 | 0.685225 | -55.2% |
| Sprite batch | 0.451851 | 2.026747 | +348.5% | 1.420714 | 0.714390 | -49.7% |
| Scrolling scene | 4.570812 | 5.429707 | +18.8% | 8.994428 | 3.601005 | -60.0% |

## CUI

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/cui-benchmarks.json) measured 2026-12-16. [Raw samples](cui.json) measured 2026-12-26T19:40:38+00:00.

All 57 RGBA digests per scene matched direct C, every pair and the earlier baseline. Both implementations became faster. The initial driver link failed before timing. The working driver links the SDK JSON host and uses the current header and package import paths.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Button activation | 0.790728 | 0.461171 | -41.7% | 0.748013 | 0.465647 | -37.7% |
| Button grid | 3.112163 | 1.867941 | -40.0% | 3.000052 | 1.862952 | -37.9% |
| Mixer | 4.216047 | 2.563559 | -39.2% | 4.123527 | 2.610578 | -36.7% |
| Channel monitor | 1.117469 | 0.581581 | -48.0% | 0.935478 | 0.564972 | -39.6% |
| Session notes | 0.438621 | 0.241520 | -44.9% | 0.376421 | 0.246090 | -34.6% |
| Short signal | 11.695203 | 6.788283 | -42.0% | 11.523401 | 6.761146 | -41.3% |
| Long signal | 33.920974 | 19.370480 | -42.9% | 31.996272 | 19.476209 | -39.1% |
| Theme switch | 13.676968 | 7.992802 | -41.6% | 13.881915 | 8.246320 | -40.6% |

## WASM-4

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/wasm4-benchmarks.json) measured 2026-12-17. [Raw samples](wasm4.json) measured 2026-12-26T19:41:44.147Z.

The initial harness required obsolete zero feature bits. The fresh run used the current ZX01 mask and compared all seven seeded framebuffers per workload across both engines. The 128-call brackets exclude the separate execution diagnostic. It found 68 image bodies, 68 JavaScript compiled bodies, 21 numeric candidates and 13 linked roots. All 16,926 numeric attempts succeeded, with zero guard rejections and zero interpreted entries. Chromium changed from 156.0.8078.114 to 156.0.8078.159.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Horizontal lines | 0.003203 | 0.009648 | +201.2% | 0.002910 | 0.002910 | +0.0% |
| Vertical lines | 0.005078 | 0.048750 | +860.0% | 0.002891 | 0.002930 | +1.4% |
| Spokes | 0.022539 | 0.087480 | +288.1% | 0.012012 | 0.012090 | +0.7% |
| Rectangles | 0.015352 | 0.039590 | +157.9% | 0.022305 | 0.022910 | +2.7% |
| Ovals | 0.017441 | 0.130742 | +649.6% | 0.023105 | 0.023770 | +2.9% |
| Monochrome sprites | 0.038496 | 0.114316 | +197.0% | 0.019687 | 0.019414 | -1.4% |
| Four-color sprites | 0.038398 | 0.114785 | +198.9% | 0.020605 | 0.020371 | -1.1% |
| Atlas regions | 0.013086 | 0.032754 | +150.3% | 0.007480 | 0.007344 | -1.8% |
| Bitmap labels | 0.020313 | 0.059609 | +193.5% | 0.036387 | 0.035781 | -1.7% |

## Android LÖVE

Both apps used the same PowerVR Rogue GE8320 on Android 9, ARMv7. The numeric loop was the only ZX improvement. Pixel callbacks went from 21.420 to 980.186 ms while stock stayed near 8.5 ms. Rigid bodies and contact detection still beat stock despite regressing against the earlier ZX values. The current ZX guest returns a LuaJIT compatibility version. This run has no execution counters. The host also ran independent app builds during the device test. Both disposable packages were removed and their absence was verified.

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-android.json) measured 2026-12-16. [Raw samples](love-android.json) measured 2026-12-27T00:03:51+00:00. [Input checks](love-android-inputs.json) cover 2,519 files. All 960 samples passed validation. ZX was faster than the current reference in 2 of 24 workloads.

Across 24 comparable rows, ZX improved on 1 and slowed on 23. Median row time changed by +263.8% on ZX and -0.4% on the reference.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 23.594577 | 10.640885 | -54.9% | 8.658615 | 8.636885 | -0.3% |
| Entity updates | 29.299346 | 42.194423 | +44.0% | 5.673769 | 5.841269 | +3.0% |
| Draw order | 3.755308 | 9.612231 | +156.0% | 4.321346 | 4.294885 | -0.6% |
| Dialogue assembly | 1.450115 | 16.568885 | +1,042.6% | 0.568692 | 0.561500 | -1.3% |
| Camera transform | 15.265193 | 251.853346 | +1,549.9% | 3.606154 | 3.571962 | -0.9% |
| Path sampling | 12.896307 | 201.894922 | +1,465.5% | 7.597962 | 7.595654 | -0.0% |
| Rigid bodies | 2.785538 | 7.740000 | +177.9% | 26.928577 | 27.018538 | +0.3% |
| Contact detection | 1.664384 | 4.006500 | +140.7% | 7.556231 | 7.676153 | +1.6% |
| Event dispatch | 5.385731 | 71.239731 | +1,222.7% | 8.462385 | 8.517231 | +0.6% |
| SHA-256 | 17.627884 | 47.653770 | +170.3% | 21.737385 | 21.936500 | +0.9% |
| Base64 | 5.754923 | 41.555730 | +622.1% | 24.943962 | 25.062038 | +0.5% |
| zlib compression | 6.900769 | 24.043385 | +248.4% | 17.974923 | 18.028423 | +0.3% |
| lz4 compression | 0.701462 | 16.598346 | +2,266.3% | 1.113307 | 1.096423 | -1.5% |
| Packet encoding | 13.550731 | 73.674539 | +443.7% | 3.471538 | 3.474385 | +0.1% |
| Save and reload | 6.093808 | 22.497577 | +269.2% | 17.868923 | 17.692462 | -1.0% |
| PCM samples | 23.241346 | 312.638115 | +1,245.2% | 7.205923 | 7.085692 | -1.7% |
| Pixel shading | 25.771307 | 480.914462 | +1,766.1% | 11.958077 | 11.808731 | -1.2% |
| Image copying | 2.118038 | 7.278384 | +243.6% | 2.147808 | 2.133385 | -0.7% |
| PNG round trip | 0.985462 | 10.785808 | +994.5% | 4.092423 | 4.130154 | +0.9% |
| Pixel callbacks | 21.420423 | 980.185962 | +4,475.9% | 8.503269 | 8.549847 | +0.5% |
| Tiled geometry | 6.100846 | 18.184846 | +198.1% | 5.148308 | 4.837846 | -6.0% |
| Sprite draws | 6.446077 | 18.768307 | +191.2% | 6.106885 | 5.661962 | -7.3% |
| Sprite batch | 6.974115 | 24.996577 | +258.4% | 6.290846 | 5.608885 | -10.8% |
| Scrolling scene | 51.415193 | 90.682423 | +76.4% | 44.115153 | 43.207270 | -2.1% |

## React Native

Four alternating pairs on the Moto compared the ZX grid with React Native 0.88.1 and release Hermes. Each timed tap includes dispatch, drawing and readback of all 144 cell centers. Startup and the reset tap are excluded. The reference median took 1.87–4.78 times as long as the ZX median, depending on the pattern. The updated probe reads the renderer’s `SurfaceView` when present. Dashes omit changes against the older window-only probe because the readback path changed. The four disposable packages were removed. An independent device check confirmed no grid or LÖVE packages or retained data remained.

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/react-native-benchmarks.json) measured 2026-12-16. [Raw samples](react-native.json) measured 2026-12-27T00:10:48+00:00. [Input checks](react-native-inputs.json) cover 2,551 files. All 320 samples passed validation. ZX was faster than the current reference in 8 of 8 workloads.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Single cell | 43.221270 | 16.429577 | — | 81.009807 | 78.555385 | — |
| Row | 57.342500 | 47.739307 | — | 75.053115 | 89.139654 | — |
| Column | 56.286924 | 46.181692 | — | 91.254962 | 94.220307 | — |
| Diagonal | 57.549923 | 46.287923 | — | 90.905308 | 94.610578 | — |
| Border | 56.533154 | 46.813654 | — | 90.262654 | 96.410000 | — |
| Checkerboard | 56.077807 | 43.449923 | — | 107.247730 | 114.193078 | — |
| Stripes | 55.450115 | 45.603539 | — | 109.933962 | 113.054154 | — |
| Entire grid | 56.735231 | 43.917731 | — | 127.948307 | 134.870269 | — |

## Web LÖVE

Chromium changed from 156.0.8078.114 to 156.0.8078.159. Both runs used the same LÖVE.js revision, WebGL 1 for stock and WebGL 2 for ZX. The numeric loop reports time per call in a 64-call batch. Its earlier 0.003125 ms median makes the percentage particularly sensitive to the denominator. The scrolling scene improved on both engines and was the only current ZX win. The raw engine string in the ZX report is a compatibility value. This run supplies no per-body counters.

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-web.json) measured 2026-12-16. [Raw samples](love-web.json) measured 2026-12-27T00:15:35+00:00. [Input checks](love-web-inputs.json) cover 2,475 files. All 960 samples passed validation. ZX was faster than the current reference in 1 of 24 workloads.

Across 24 comparable rows, ZX improved on 6 and slowed on 18. Median row time changed by +409.2% on ZX and -46.6% on the reference.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 0.003125 | 30.228398 | +967,208.7% | 1.779844 | 0.902383 | -49.3% |
| Entity updates | 0.137500 | 29.892500 | +21,640.0% | 2.182500 | 1.172500 | -46.3% |
| Draw order | 2.335000 | 3.492500 | +49.6% | 1.067500 | 0.720000 | -32.6% |
| Dialogue assembly | 0.082500 | 3.587500 | +4,248.5% | 0.330000 | 0.170000 | -48.5% |
| Camera transform | 0.185000 | 35.912500 | +19,312.2% | 0.720000 | 0.442500 | -38.5% |
| Path sampling | 0.227500 | 29.220000 | +12,744.0% | 0.880000 | 0.490000 | -44.3% |
| Rigid bodies | 1.420000 | 1.070000 | -24.6% | 0.992500 | 0.792500 | -20.2% |
| Contact detection | 0.557500 | 0.525000 | -5.8% | 0.342500 | 0.205000 | -40.1% |
| Event dispatch | 0.702500 | 10.437500 | +1,385.8% | 1.210000 | 0.640000 | -47.1% |
| SHA-256 | 4.897500 | 5.142500 | +5.0% | 5.160000 | 2.770000 | -46.3% |
| Base64 | 1.222500 | 3.452500 | +182.4% | 5.922500 | 2.750000 | -53.6% |
| zlib compression | 0.970000 | 1.827500 | +88.4% | 2.757500 | 1.602500 | -41.9% |
| lz4 compression | 0.170000 | 1.415000 | +732.4% | 0.445000 | 0.252500 | -43.3% |
| Packet encoding | 0.230000 | 11.185000 | +4,763.0% | 0.777500 | 0.412500 | -46.9% |
| Save and reload | 1.197500 | 1.825000 | +52.4% | 1.517500 | 0.805000 | -47.0% |
| PCM samples | 0.035000 | 48.000000 | +137,042.9% | 1.605000 | 0.910000 | -43.3% |
| Pixel shading | 0.535000 | 65.260000 | +12,098.1% | 2.387500 | 1.307500 | -45.2% |
| Image copying | 0.332500 | 0.830000 | +149.6% | 0.935000 | 0.445000 | -52.4% |
| PNG round trip | 0.152500 | 1.122500 | +636.1% | 0.720000 | 0.345000 | -52.1% |
| Pixel callbacks | 0.115000 | 97.795000 | +84,939.1% | 1.447500 | 0.815000 | -43.7% |
| Tiled geometry | 4.757500 | 3.382500 | -28.9% | 7.352500 | 1.950000 | -73.5% |
| Sprite draws | 4.797500 | 3.647500 | -24.0% | 6.780000 | 2.245000 | -66.9% |
| Sprite batch | 5.867500 | 4.532500 | -22.8% | 10.162500 | 2.170000 | -78.6% |
| Scrolling scene | 46.402500 | 14.095000 | -69.6% | 52.900000 | 17.825000 | -66.3% |

## Win64 LÖVE under Wine

Both Win64 binaries ran under Wine 10.0 on Linux in one temporary prefix. This measures the compatibility layer. Native Windows remains unmeasured. Rigid bodies, contact detection and save and reload were the three current ZX wins. The last comparison also reflects a large increase in stock I/O time. The web and Wine builds used the same compiler digest recorded in the Wine report. Neither harness counts executed native bodies.

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/love-benchmarks-windows-wine.json) measured 2026-12-16. [Raw samples](love-wine.json) measured 2026-12-27T00:17:25+00:00. [Input checks](love-wine-inputs.json) cover 2,478 files. All 960 samples passed validation. ZX was faster than the current reference in 3 of 24 workloads.

Across 24 comparable rows, ZX improved on 4 and slowed on 20. Median row time changed by +182.3% on ZX and -35.7% on the reference.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 2.036300 | 0.890150 | -56.3% | 0.110850 | 0.079500 | -28.3% |
| Entity updates | 5.276400 | 2.484300 | -52.9% | 0.113850 | 0.068150 | -40.1% |
| Draw order | 0.371050 | 0.676050 | +82.2% | 0.628400 | 0.398450 | -36.6% |
| Dialogue assembly | 0.248700 | 1.586350 | +537.9% | 0.051800 | 0.029650 | -42.8% |
| Camera transform | 2.144500 | 18.145750 | +746.2% | 0.417700 | 0.236800 | -43.3% |
| Path sampling | 1.885850 | 14.943700 | +692.4% | 0.742250 | 0.487150 | -34.4% |
| Rigid bodies | 0.353950 | 0.571100 | +61.4% | 3.089350 | 2.163700 | -30.0% |
| Contact detection | 0.319850 | 0.381000 | +19.1% | 0.797350 | 0.587350 | -26.3% |
| Event dispatch | 0.801150 | 5.301850 | +561.8% | 0.639600 | 0.473500 | -26.0% |
| SHA-256 | 0.463100 | 3.174000 | +585.4% | 4.292050 | 2.804650 | -34.7% |
| Base64 | 1.031850 | 3.629950 | +251.8% | 3.580800 | 1.747200 | -51.2% |
| zlib compression | 0.671000 | 1.824250 | +171.9% | 2.239600 | 1.565700 | -30.1% |
| lz4 compression | 0.079350 | 1.440950 | +1,715.9% | 0.118000 | 0.074750 | -36.7% |
| Packet encoding | 1.852800 | 5.423750 | +192.7% | 0.425100 | 0.209650 | -50.7% |
| Save and reload | 5.672050 | 4.070150 | -28.2% | 30.012550 | 101.574250 | +238.4% |
| PCM samples | 3.499300 | 24.986050 | +614.0% | 0.027000 | 0.014750 | -45.4% |
| Pixel shading | 3.866650 | 36.250150 | +837.5% | 0.625400 | 0.580650 | -7.2% |
| Image copying | 0.434650 | 0.539000 | +24.0% | 0.463200 | 0.306700 | -33.8% |
| PNG round trip | 0.131300 | 0.596300 | +354.2% | 0.401750 | 0.261550 | -34.9% |
| Pixel callbacks | 3.457800 | 74.385250 | +2,051.2% | 0.104750 | 0.082300 | -21.4% |
| Tiled geometry | 0.754850 | 1.183550 | +56.8% | 0.967400 | 0.611100 | -36.8% |
| Sprite draws | 0.767550 | 1.299600 | +69.3% | 1.242900 | 0.722950 | -41.8% |
| Sprite batch | 0.944250 | 1.719450 | +82.1% | 1.270800 | 0.656450 | -48.3% |
| Scrolling scene | 6.650800 | 3.919250 | -41.1% | 6.251650 | 3.201850 | -48.8% |

## Material UI

[Earlier report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/mui-benchmarks.json) measured 2026-12-16. [Raw samples](mui.json) measured 2026-12-27T00:25:36.014Z. [Input checks](mui-inputs.json) cover 2,621 files. All 1,200 samples passed validation. ZX was faster than the current reference in 2 of 30 workloads.

Across 24 comparable rows, ZX improved on 0 and slowed on 24. Median row time changed by +55.1% on ZX and -44.7% on the reference.

| Workload | Earlier ZX | Current ZX | Change | Earlier reference | Current reference | Change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| counter · Load counter | 127.750000 | 142.700000 | +11.7% | 150.250000 | 75.800000 | -49.6% |
| counter · Increment a counter | 3.000000 | 5.500000 | +83.3% | 7.000000 | 4.250000 | -39.3% |
| counter · Update 40 chips | 2.800000 | 7.300000 | +160.7% | 4.800000 | 2.500000 | -47.9% |
| dashboard · Load dashboard | 162.400000 | 191.250000 | +17.8% | 247.000000 | 127.400000 | -48.4% |
| dashboard · Change reporting period | 17.150000 | 21.200000 | +23.6% | 33.050000 | 14.950000 | -54.8% |
| form · Load form | 118.500000 | 132.350000 | +11.7% | 146.950000 | 90.000000 | -38.8% |
| form · Type a character | 4.100000 | 5.500000 | +34.1% | 7.500000 | 4.700000 | -37.3% |
| form · Validate email | 3.150000 | 4.500000 | +42.9% | 5.950000 | 3.000000 | -49.6% |
| form · Check a box | 2.350000 | 3.950000 | +68.1% | 5.250000 | 2.600000 | -50.5% |
| form · Toggle a switch | 2.400000 | 3.750000 | +56.2% | 3.900000 | 1.800000 | -53.8% |
| form · Select a radio button | 2.100000 | 3.400000 | +61.9% | 4.150000 | 2.150000 | -48.2% |
| form · Move a slider | 1.950000 | 2.300000 | +17.9% | 4.500000 | 2.100000 | -53.3% |
| list · Load list | 121.050000 | 156.650000 | +29.4% | 135.650000 | 77.700000 | -42.7% |
| list · Rotate statuses | 8.200000 | 17.350000 | +111.6% | 17.100000 | 9.850000 | -42.4% |
| list · Reverse a list | 6.600000 | 17.500000 | +165.2% | 10.850000 | 5.750000 | -47.0% |
| list · Filter completed rows | 5.050000 | 13.600000 | +169.3% | 8.950000 | 5.000000 | -44.1% |
| list · Restore the list | 5.400000 | 7.600000 | +40.7% | 9.100000 | 4.950000 | -45.6% |
| list · Grow to 240 rows | 18.450000 | 55.700000 | +201.9% | 31.350000 | 17.150000 | -45.3% |
| list · Grow to 480 rows | 31.500000 | 84.650000 | +168.7% | 60.050000 | 34.150000 | -43.1% |
| shell · Load shell | 129.600000 | 150.800000 | +16.4% | 152.350000 | 99.550000 | -34.7% |
| shell · Change tabs | 4.200000 | 11.100000 | +164.3% | 13.650000 | 7.750000 | -43.2% |
| shell · Expand the guide | 2.900000 | 4.750000 | +63.8% | 6.700000 | 4.350000 | -35.1% |
| shell · Open a dialog | 9.450000 | 14.550000 | +54.0% | 23.200000 | 14.700000 | -36.6% |
| shell · Dismiss a dialog | 4.050000 | 4.150000 | +2.5% | 205.650000 | 201.350000 | -2.1% |
| showcase · Load showcase | 135.350000 | 184.500000 | — | 187.000000 | 105.750000 | — |
| showcase · Add to cart | 4.500000 | 7.350000 | — | 6.300000 | 3.850000 | — |
| showcase · Show the cart table | 5.850000 | 7.850000 | — | 13.700000 | 6.650000 | — |
| showcase · Show the cart alert | 3.200000 | 5.400000 | — | 8.450000 | 4.900000 | — |
| showcase · Play music | 3.100000 | 5.350000 | — | 4.350000 | 2.050000 | — |
| showcase · Adjust the volume | 3.250000 | 3.550000 | — | 5.700000 | 2.900000 | — |

The six showcase rows use the gallery's current source, including its imported stylesheet. Both builds must lay out the sampler above the two side-by-side cards. The earlier report lacks this stylesheet identity. Dashes exclude those six rows from the historical comparison. The React and Material versions stayed fixed, while Chromium and Node changed. The two current ZX wins were opening and dismissing the dialog.
