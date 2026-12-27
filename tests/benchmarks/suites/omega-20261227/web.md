# LÖVE.js versus ZX in Chromium, 27 December 2026

ZX won **21 of 24 workloads** and 84 of 96 alternating pairs. It won one workload in [the previous web run](../omega-20261226/love-web.json). Twenty ratios now exceed 1.5×. The geometric mean is 4.127×, or 3.280× without the numeric loop and 2.820× without either that loop or PCM samples. These web measurements are separate from the [Linux, Android and Wine results](round-nine.md).

Three workloads lost all four pairs. Rigid bodies took 2.34 times the stock duration and was the only ZX regression, up 25.93%. Contact detection improved 16.19% but still took 2.20 times as long. SHA-256 improved 45.45% and remained 3.22% slower than stock. The ratios include changes in the reference player’s measured time. Shared host load and SDK changes limit attribution.

The [raw samples](love-web-9b.json) cover 960 timed calls or batches, with two warmups and five samples per process. Each row compares medians in milliseconds and each player's change from its own earlier median. The numeric loop ran 64 calls per sample on each side with time normalized per call. Its displayed −100.00% change reflects rounding of a nonzero duration.

| Workload | Prior ZX | ZX | Stock | Stock / ZX | Pairs won | ZX change | Stock change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Numeric loop | 30.228398 | 0.001094 | 0.889102 | 812.893× | 4/4 | -100.00% | -1.47% |
| Entity updates | 29.892500 | 0.047500 | 1.185000 | 24.947× | 4/4 | -99.84% | +1.07% |
| Draw order | 3.492500 | 0.230000 | 0.717500 | 3.120× | 4/4 | -93.41% | -0.35% |
| Dialogue assembly | 3.587500 | 0.045000 | 0.167500 | 3.722× | 4/4 | -98.75% | -1.47% |
| Camera transform | 35.912500 | 0.067500 | 0.405000 | 6.000× | 4/4 | -99.81% | -8.47% |
| Path sampling | 29.220000 | 0.125000 | 0.480000 | 3.840× | 4/4 | -99.57% | -2.04% |
| Rigid bodies | 1.070000 | 1.347500 | 0.575000 | 0.427× | 0/4 | +25.93% | -27.44% |
| Contact detection | 0.525000 | 0.440000 | 0.200000 | 0.455× | 0/4 | -16.19% | -2.44% |
| Event dispatch | 10.437500 | 0.375000 | 0.630000 | 1.680× | 4/4 | -96.41% | -1.56% |
| SHA-256 | 5.142500 | 2.805000 | 2.717500 | 0.969× | 0/4 | -45.45% | -1.90% |
| Base64 | 3.452500 | 0.615000 | 2.740000 | 4.455× | 4/4 | -82.19% | -0.36% |
| zlib compression | 1.827500 | 0.725000 | 1.610000 | 2.221× | 4/4 | -60.33% | +0.47% |
| lz4 compression | 1.415000 | 0.122500 | 0.250000 | 2.041× | 4/4 | -91.34% | -0.99% |
| Packet encoding | 11.185000 | 0.115000 | 0.412500 | 3.587× | 4/4 | -98.97% | +0.00% |
| Save and reload | 1.825000 | 0.607500 | 0.780000 | 1.284× | 4/4 | -66.71% | -3.11% |
| PCM samples | 48.000000 | 0.010000 | 0.910000 | 91.000× | 4/4 | -99.98% | +0.00% |
| Pixel shading | 65.260000 | 0.122500 | 1.292500 | 10.551× | 4/4 | -99.81% | -1.15% |
| Image copying | 0.830000 | 0.137500 | 0.475000 | 3.455× | 4/4 | -83.43% | +6.74% |
| PNG round trip | 1.122500 | 0.090000 | 0.352500 | 3.917× | 4/4 | -91.98% | +2.17% |
| Pixel callbacks | 97.795000 | 0.065000 | 0.825000 | 12.692× | 4/4 | -99.93% | +1.23% |
| Tiled geometry | 3.382500 | 1.035000 | 1.897500 | 1.833× | 4/4 | -69.40% | -2.69% |
| Sprite draws | 3.647500 | 0.987500 | 2.060000 | 2.086× | 4/4 | -72.93% | -8.24% |
| Sprite batch | 4.532500 | 0.902500 | 2.067500 | 2.291× | 4/4 | -80.09% | -4.72% |
| Scrolling scene | 14.095000 | 6.142500 | 15.947500 | 2.596× | 4/4 | -56.42% | -10.53% |

The [web command](../../love/README.md) ran on Omega with Chromium 156.0.8078.159 and SwiftShader in fresh profiles on a private display. Stock used pinned LÖVE.js 11.5 with WebGL 1 and ZX used WebGL 2. The Lua and stock archive hashes matched the prior run. The [receipt](love-web-9b-inputs.json) records 2,781 stable files. The first attempt stopped before timing because the private Chromium socket path was too long. The accepted run used the short path for the same task directory.
