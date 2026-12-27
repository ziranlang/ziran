# LÖVE 11.5 and ZX on Omega, 27 December 2026

## Linux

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
