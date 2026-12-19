# LÖVE Windows versus ZX under Wine

The 19 December capture ran the Win64 LÖVE 11.5 player and a Win64 ZX build
in one disposable Wine 10 prefix (`execution: "wine"`) on the same host, both
rendering through Mesa llvmpipe with the same OpenGL 4.5 core profile string.
Wine is a separate compatibility measurement: it cannot establish native
Windows performance.

Across the 24 median ratios, ZX took **20.20×** as long as stock LÖVE (geometric mean) and was faster on 6 of them.

| Workload | LÖVE (ms) | ZX (ms) | ZX / LÖVE |
|---|---:|---:|---:|
| Numeric loop | 0.1114 | 328.1002 | 2945.24× |
| Entity updates | 0.1089 | 247.8166 | 2276.68× |
| Draw order | 0.6065 | 19.4380 | 32.05× |
| Dialogue assembly | 0.0517 | 11.4791 | 222.03× |
| Camera transform | 0.4047 | 83.6853 | 206.78× |
| Path sampling | 0.7302 | 74.6276 | 102.20× |
| Rigid bodies | 3.0667 | 2.6109 | 0.85× |
| Contact detection | 0.8714 | 1.4407 | 1.65× |
| Event dispatch | 0.7755 | 35.5637 | 45.86× |
| SHA-256 | 4.1296 | 0.5471 | 0.13× |
| Base64 | 3.4872 | 1.1340 | 0.33× |
| zlib compression | 2.3368 | 0.8268 | 0.35× |
| lz4 compression | 0.1155 | 0.2177 | 1.88× |
| Packet encoding | 0.4132 | 35.5789 | 86.12× |
| Save and reload | 25.4560 | 5.2993 | 0.21× |
| PCM samples | 0.0265 | 170.5650 | 6424.29× |
| Pixel shading | 0.6231 | 154.1052 | 247.30× |
| Image copying | 0.4609 | 1.5805 | 3.43× |
| PNG round trip | 0.5362 | 0.1341 | 0.25× |
| Pixel callbacks | 0.1159 | 92.9992 | 802.41× |
| Tiled geometry | 0.9779 | 15.7366 | 16.09× |
| Sprite draws | 1.0401 | 15.0961 | 14.51× |
| Sprite batch | 0.9429 | 15.2913 | 16.22× |
| Scrolling scene | 5.2759 | 809.0972 | 153.36× |

## Method

Four alternating pairs started two fresh processes each; every workload got
two warmups and five timed samples per process (40 timed samples per
side per workload). Both participants checked every result byte after timing.
The run recorded 2cae19de8 with local changes
(`modified: true`). The raw report is preserved as
`love-windows-wine-current-20261219.json` with SHA-256 `edbdbc274a68950a5b50e84ec2f4b54b6950cca49d3a9a23bc845be334df3152`.

## Conditions

The capture ran with the standing CPU miner on this machine active, so the
absolute times are inflated against quieter references; the two participants
of each row ran minutes apart in the same capture, which is what these ratios
compare. This report has no earlier Wine score to compare against. The Win64
ZX executable was cross-built through the Shovey checkout's pinned UCRT64
toolchain and its checksummed dependency resolver, and the disposable prefix
was shut down with `wineserver` before removal.
