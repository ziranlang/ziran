# Omega benchmark diagnostics, 26 December 2026

These are pre-d19 measurements on the shared AMD Ryzen 9 9950X Linux host. The SDK was modified. No release candidate was selected. The measurements are independent of the website and no app locks were changed. The SDK build compiler was byte-identical across the three groups in the first table. The before and after source manifests matched for each run. All times are milliseconds.

Each row of that table compares two fresh processes or browser visits per pair across four alternating pairs, two warmups and five timed samples per side per pair. The change is the relative difference between the current ZX median and the earlier ZX median. Reference time changes are shown separately. Shared host load, browser changes and SDK changes limit attribution. The percentages describe observations, without significance estimates.

| Group | ZX faster / slower than earlier | ZX faster than current reference | Median ZX time change across rows | Median reference time change across rows |
| --- | ---: | ---: | ---: | ---: |
| [Linux LÖVE](love-linux.json) | 0 / 24 | 3 / 24 | +1554.6% | -42.6% |
| [CUI](cui.json) | 8 / 0 | 5 / 8 | -41.8% | -38.5% |
| [WASM-4](wasm4.json) | 0 / 9 | 0 / 9 | +198.9% | +0.0% |

The [receipts](inputs.json) record the managed commands, load averages, revisions, baseline and output checksums and matching digests of the sorted path-to-hash maps from `page_inputs.py`. Recompute the tables with [compare_workloads.py](../../compare_workloads.py) against the recorded baseline hashes. No original measurement was replaced.

See the separate [ZX01 comparison](zx01.md) for 59 runtime and workload combinations, including five new measurements. The runtime comparison has its own SDK build and sampling protocol.

The [Shovey Linux report](shovey.md) covers the seven rendered pairs, campaign replay, separate phase measurements and execution counts. See the [input inventory](inventory.md) for host and baseline limitations.

## Linux LÖVE

[Earlier report](../../../../site/assets/love-benchmarks-linux.json) measured 2026-12-16. [Raw samples](love-linux.json) measured 2026-12-26T19:39:38+00:00.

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

[Earlier report](../../../../site/assets/cui-benchmarks.json) measured 2026-12-16. [Raw samples](cui.json) measured 2026-12-26T19:40:38+00:00.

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

[Earlier report](../../../../site/assets/wasm4-benchmarks.json) measured 2026-12-17. [Raw samples](wasm4.json) measured 2026-12-26T19:41:44.147Z.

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
