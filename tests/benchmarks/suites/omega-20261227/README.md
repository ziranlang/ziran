# LÖVE 11.5 and ZX on Omega, 27 December 2026

## Linux after the second round

ZX won **22 of 24 workloads**. The geometric mean of stock time divided by ZX time was **3.383×**, or **2.963×** without the numeric loop. All 24 ZX medians improved against 26 December. The [first round](#linux-after-the-first-round) used the same runner and machine. Compared with that round, 22 ZX medians improved. Tiled geometry rose 3.18% and sprite draws rose 7.48%. Both still beat stock.

Contact detection took 7.61% longer than stock and lost in every process pair. Entity updates took 0.74% longer by the pooled median, a gap of 0.000460 ms. ZX won three of four individual pairs on that task, so the small difference is sensitive to the aggregation. Sprite batching, image copying, scrolling, PCM samples and dialogue assembly all moved ahead of stock.

The [raw results](love-linux-2.json) contain 960 valid samples. All 2,620 input hashes in the [receipt](love-linux-2-inputs.json) matched across the run. The SDK had local changes. The LÖVE module was clean at `4cddf39`. The compiler included `614c4bf`, Lua was at `ed2170f` and math at `80ecef8`. Separate debugger runs of the two test games reached the native code for scrolling draws, captured sprite batches, image pastes and repeated samples. No debugger was attached for timings. The method and units are the same as below. Both change columns use 26 December as their baseline.

| Workload | Earlier ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 7.622956 | 0.001125 | 0.079795 | 70.926× | -99.985% | -2.64% |
| Entity updates | 10.643141 | 0.062590 | 0.062130 | 0.993× | -99.412% | +1.64% |
| Draw order | 3.475142 | 0.138366 | 0.687855 | 4.971× | -96.018% | -1.66% |
| Dialogue assembly | 2.302853 | 0.016580 | 0.027640 | 1.667× | -99.280% | -7.71% |
| Camera transform | 17.119237 | 0.029310 | 0.196840 | 6.716× | -99.829% | +0.33% |
| Path sampling | 14.377527 | 0.045930 | 0.216250 | 4.708× | -99.681% | +2.63% |
| Rigid bodies | 0.530691 | 0.486511 | 0.802780 | 1.650× | -8.325% | -1.17% |
| Contact detection | 0.288506 | 0.254976 | 0.236950 | 0.929× | -11.622% | -0.19% |
| Event dispatch | 6.245711 | 0.163201 | 0.265920 | 1.629× | -97.387% | -0.39% |
| SHA-256 | 2.646479 | 0.410756 | 2.756470 | 6.711× | -84.479% | -3.13% |
| Base64 | 3.115646 | 0.457676 | 1.381405 | 3.018× | -85.310% | -1.95% |
| zlib compression | 1.759701 | 0.321286 | 1.265895 | 3.940× | -81.742% | -1.05% |
| lz4 compression | 1.282214 | 0.039855 | 0.067205 | 1.686× | -96.892% | -0.50% |
| Packet encoding | 6.963438 | 0.056115 | 0.229645 | 4.092× | -99.194% | -0.14% |
| Save and reload | 1.210099 | 0.183970 | 9.837265 | 53.472× | -84.797% | -1.61% |
| PCM samples | 23.353222 | 0.006295 | 0.018380 | 2.920× | -99.973% | -1.29% |
| Pixel shading | 34.740426 | 0.056240 | 0.286575 | 5.096× | -99.838% | +26.33% |
| Image copying | 1.480800 | 0.197300 | 0.277920 | 1.409× | -86.676% | +11.10% |
| PNG round trip | 4.025443 | 0.063150 | 0.260810 | 4.130× | -98.431% | -1.24% |
| Pixel callbacks | 61.897770 | 0.023865 | 0.069115 | 2.896× | -99.961% | +0.30% |
| Tiled geometry | 1.736596 | 0.361021 | 0.532910 | 1.476× | -79.211% | -10.99% |
| Sprite draws | 1.675580 | 0.341826 | 0.637095 | 1.864× | -79.600% | -7.02% |
| Sprite batch | 2.026747 | 0.262686 | 0.626930 | 2.387× | -87.039% | -12.24% |
| Scrolling scene | 5.429707 | 1.637440 | 3.692330 | 2.255× | -69.843% | +2.54% |

## Linux after the first round

ZX beat stock LÖVE with LuaJIT on **17 of 24 workloads**, up from [3 of 24 on the same machine](../omega-20261226/README.md#linux-löve). The geometric mean of the 24 stock-to-ZX median time ratios was **2.267×**. Removing the unusually short numeric loop gives 1.960×. The ratio describes these individual tasks. The [rendered Shovey test](../omega-20261226/shovey.md) measures a separate game from launch to exit.

Entity updates took 8.52× as long as stock, sprite batches 3.24×, image copying 1.86× and scrolling 1.56×. PCM samples, dialogue assembly and contact detection took 22–25% longer. Compared with the previous ZX run, 23 medians fell. Rigid bodies rose by 0.000391 ms (0.074%) and still beat stock. Small differences may reflect run-to-run variation.

The [raw results](love-linux.json) include all 960 timed samples. The [input receipt](love-linux-inputs.json) covers 2,611 files. Their path and content hashes matched before and after. The shared SDK had local changes. The host was an AMD Ryzen 9 9950X running Linux x86-64 with Mesa llvmpipe on a private display. Both players ran the same unchanged `main.lua`. The ZX player ran the compiled portable image. The engine string in that image is a compatibility label. This run did not count interpreted or native entries.

The [runner](../../love/README.md) starts four alternating pairs of fresh processes. Each player warms up twice per task and records five timed calls in each pair. All result checks passed. Each time below is the median of 20 samples in milliseconds. Ratios above 1 favor ZX. The two percentage columns compare each player with its own [26 December samples](../omega-20261226/love-linux.json) using [compare_workloads.py](../../compare_workloads.py). The input digest is SHA-256 of the sorted path-to-hash map encoded by Python `json.dumps(files, sort_keys=True, separators=(',', ':'))` in UTF-8.

| Workload | Earlier ZX | ZX | Stock | Stock / ZX | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 7.622956 | 0.001225 | 0.078685 | 64.234× | -99.984% | -4.00% |
| Entity updates | 10.643141 | 0.504407 | 0.059230 | 0.117× | -95.261% | -3.10% |
| Draw order | 3.475142 | 0.142555 | 0.662725 | 4.649× | -95.898% | -5.25% |
| Dialogue assembly | 2.302853 | 0.032146 | 0.026370 | 0.820× | -98.604% | -11.95% |
| Camera transform | 17.119237 | 0.030270 | 0.190990 | 6.310× | -99.823% | -2.65% |
| Path sampling | 14.377527 | 0.048320 | 0.202990 | 4.201× | -99.664% | -3.67% |
| Rigid bodies | 0.530691 | 0.531082 | 0.780840 | 1.470× | +0.074% | -3.87% |
| Contact detection | 0.288506 | 0.281396 | 0.231230 | 0.822× | -2.464% | -2.60% |
| Event dispatch | 6.245711 | 0.168646 | 0.257655 | 1.528× | -97.300% | -3.48% |
| SHA-256 | 2.646479 | 0.430066 | 2.828740 | 6.577× | -83.750% | -0.59% |
| Base64 | 3.115646 | 0.477912 | 1.350645 | 2.826× | -84.661% | -4.13% |
| zlib compression | 1.759701 | 0.341122 | 1.266690 | 3.713× | -80.615% | -0.99% |
| lz4 compression | 1.282214 | 0.041185 | 0.066960 | 1.626× | -96.788% | -0.86% |
| Packet encoding | 6.963438 | 0.058785 | 0.216830 | 3.689× | -99.156% | -5.72% |
| Save and reload | 1.210099 | 0.189850 | 10.922320 | 57.531× | -84.311% | +9.24% |
| PCM samples | 23.353222 | 0.017485 | 0.013995 | 0.800× | -99.925% | -24.84% |
| Pixel shading | 34.740426 | 0.057501 | 0.229655 | 3.994× | -99.834% | +1.24% |
| Image copying | 1.480800 | 0.451482 | 0.242570 | 0.537× | -69.511% | -3.03% |
| PNG round trip | 4.025443 | 0.065790 | 0.251810 | 3.827× | -98.366% | -4.64% |
| Pixel callbacks | 61.897770 | 0.026885 | 0.066330 | 2.467× | -99.957% | -3.74% |
| Tiled geometry | 1.736596 | 0.349881 | 0.531035 | 1.518× | -79.852% | -11.30% |
| Sprite draws | 1.675580 | 0.318041 | 0.663200 | 2.085× | -81.019% | -3.21% |
| Sprite batch | 2.026747 | 1.967682 | 0.607075 | 0.309× | -2.914% | -15.02% |
| Scrolling scene | 5.429707 | 5.329550 | 3.406040 | 0.639× | -1.845% | -5.41% |
