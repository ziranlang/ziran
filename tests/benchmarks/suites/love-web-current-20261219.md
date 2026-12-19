# LÖVE.js versus ZX on the web

The 19 December scored capture ran the same `main.lua` under stock LÖVE.js
11.5 and the ZX web export in Chromium 156.0.8078.114 (SwiftShader) served
from one loopback origin: LÖVE renders through WebGL 1, ZX through WebGL 2,
and both copy the canvas back through the same RGBA8 comparison path. This is
the first completed scored web run: earlier attempts aborted because the ZX
page needs about 476 s for all 24 workloads while the harness waited only
120 s for the finish marker inside a 200 s outer timeout. A diagnostic
reproduction with a 600 s wait finished all 24 (WALL_MS=475846) and the
committed harness now waits 600 s inside 700 s (98be119fc). Each page load
logs one harmless 404 console line: Chromium's automatic `/favicon.ico`
request, which the benchmark server does not serve; every referenced asset
returns 200 and the result parser ignores the line.

Across the 24 median ratios, ZX took **21.33×** as long as stock LÖVE (geometric mean) and was faster on 3 of them.

| Workload | LÖVE (ms) | ZX (ms) | ZX / LÖVE |
|---|---:|---:|---:|
| Numeric loop | 1.7187 | 998.3023 | 580.86× |
| Entity updates | 2.1650 | 782.7575 | 361.55× |
| Draw order | 1.0425 | 62.3075 | 59.77× |
| Dialogue assembly | 0.3050 | 36.6775 | 120.25× |
| Camera transform | 0.7000 | 277.5725 | 396.53× |
| Path sampling | 0.8150 | 242.9075 | 298.05× |
| Rigid bodies | 0.9275 | 9.0700 | 9.78× |
| Contact detection | 0.3575 | 4.5900 | 12.84× |
| Event dispatch | 1.1525 | 122.3300 | 106.14× |
| SHA-256 | 4.9950 | 5.2850 | 1.06× |
| Base64 | 5.8150 | 1.5700 | 0.27× |
| zlib compression | 2.6750 | 1.3925 | 0.52× |
| lz4 compression | 0.4350 | 0.6925 | 1.59× |
| Packet encoding | 0.7125 | 119.8875 | 168.26× |
| Save and reload | 1.3925 | 1.9275 | 1.38× |
| PCM samples | 1.5500 | 610.8500 | 394.10× |
| Pixel shading | 2.2975 | 547.4050 | 238.26× |
| Image copying | 0.8025 | 4.3350 | 5.40× |
| PNG round trip | 0.6850 | 0.2800 | 0.41× |
| Pixel callbacks | 1.4125 | 302.2500 | 213.98× |
| Tiled geometry | 6.1850 | 57.9425 | 9.37× |
| Sprite draws | 7.1125 | 55.8150 | 7.85× |
| Sprite batch | 6.9125 | 57.3875 | 8.30× |
| Scrolling scene | 59.6800 | 1327.2425 | 22.24× |

## Method

Four alternating pairs started two fresh processes each; every workload got
two warmups and five timed samples per process (40 timed samples per
side per workload). Both participants checked every result byte after timing.
The run recorded 2cae19de8 with local changes
(`modified: true`). The raw report is preserved as
`love-web-current-20261219.json` with SHA-256 `84307cc31ab01b6fd84038b8808b59a9a96960d6cf6ab02041e7bcafef795a5c`.

## Conditions

The capture ran with the standing CPU miner on this machine active, so the
absolute times are inflated against quieter references; the two participants
of each row ran minutes apart in the same capture, which is what these ratios
compare. This report has no earlier web score to compare against.
