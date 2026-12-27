# cleverWASM on Omega, 26–27 December 2026

**159 of 162 workloads produced complete pairs**, up from 152 on 17 December. Eight gained a pair and one lost it. ZX beat the JIT in Fibonacci and CRC32. The JIT won the other 157. The geometric mean of ZX median time divided by JIT median time was 62.08×. The same comparison using 95th percentiles was 57.68×. An offline check in Chromium reproduced both values and checked all 12 groups.

On the **151 inputs paired in both captures**, the geometric mean ZX time fell 70.3% and the JIT time rose 2.9%. The ZX/JIT ratio fell from 219.49× to 63.27×. ZX medians fell for 150 inputs. The one increase was LZ4 HC, from 49.5114 to 49.5237 ms (+0.025%). There is no significance estimate for that small difference. The JIT improved on 21 inputs and slowed on 130.

## Unpaired inputs

| Input | What happened |
| --- | --- |
| `compute/num-bigint-rsa-modpow` | The ZX validation process exceeded 15 seconds. Its earlier median was 938.002 ms per call. This is the lost pair. |
| `serialization/tinygo-json-twitter-parse` | ZX finished. All four reference processes returned 3 for incomplete native compilation. |
| `text/wasmparser-module-walk` | WABT 1.0.39 wasm2c reported a memory access out of bounds before generating the guest. A focused check reproduced the error with and without debug names. |

The new report contains 3,200 successful ZX samples and 3,220 JIT samples. Only 3,180 per side belong to complete pairs. The 160 validated ZX profiles recorded 231,283,104 compiled entries across 10,808 entered image bodies and zero interpreted entries. Body counts sum distinct functions per image, including guest adapters. They exclude the native runner and externally compiled host. Independent checks compared retained source, graph, image, native library, profile and diagnostic hashes where present and recounted the execution profiles.

## What was measured

The [archived Linux report](https://git.waozi.xyz/ziran/ziran/src/commit/e95baab83d375f4f00140bab01e4a7e6506907e3/site/assets/cleverwasm-benchmarks-linux.json) is the exact 17 December ZX04 capture. The [new ZX01 report](cleverwasm.json) uses the same 162 Wasm files, exports, arguments, expected values, native platform, operating system, CPU model and logical CPU 31. Rebuilding the pinned cleverWASM JIT produced the same executable hash as the archive. Both engines checked every warmup and sample against the original result. Each workload used four pairs of fresh processes, reversing launch order between pairs. Three warmups per process precede five timed calls. Each reported median covers 20 calls. The 15-second per-process deadline includes setup and warmups.

The [receipts](cleverwasm-inputs.json) record the commands, hashes, memory limits and original errors. The modified SDK was based on `be51499bc0173facc11ebbe28a0429658d9afae6`. The build and freeze checked 1,361 source files. After freezing, 48 paths in the live checkout changed. The compiler, runner, JIT, Wasm files, 856 frozen SDK files, 536 external host input files, 19 harness files and toolchains were checked against their respective manifests. The two runs used the same compiler and runner hashes. Each had its own harness manifest. The updated validator changed how the two host call graphs are checked. All 159 rows outside the three remeasured cases were retained unchanged. Earlier aborted attempts contributed no samples.

The first complete run paired 156 inputs. The original 65 and expanded 76 each passed in full. The two external calls initially failed profile validation because the current compiler omitted an unused ABI copy. Both rechecks used identical source, graph, image and profile hashes to the original attempts. In `calls/host-to-wasm`, the export had eight compiled entries. The graph shows both forwarding calls, with no separate frames for the inlined wrapper or guest. In `calls/wasm-to-host`, the export, wrapper and guest each had eight entries and the profiler counted 8,000,000 native callbacks. The process verified one million callbacks per invocation.

The SQL parser package exceeded the initial 4 GiB sampled aggregate RSS limit. The follow-up allowed 7 GiB for the three selected cases after checking free memory. The successful package took 329.770 seconds and peaked at 4,803,473,408 sampled bytes across the driver and its children. The timing parameters did not change. The per-process measurement excludes translation, packaging, module initialization, profiling and startup. Timing changes can include the adapter changes for DataView, quiet NaNs and host calls, as well as shared host load. They do not isolate a compiler optimization.

## Reproduction

Use the [full capture commands](../../README.md) with the pinned corpus and reference build. These were the two capture invocations, with `$work` and `$followup` set to fresh directories. The second command applies only to a verified source run in which those three rows failed. Never replace successful timings with a retry.

```sh
b=tests/benchmarks/cleverwasm
nice -n 15 python3 -B "$b/refresh.py" --inputs "$inputs" --work "$work" \
  --cpu 31 --memory-mib 4096 --all --external-calls --adapter-transition
nice -n 15 python3 -B "$b/refresh.py" --inputs "$inputs" --work "$followup" \
  --cpu 31 --memory-mib 7168 --external-calls --remeasure-errors "$work" --indices 10,11,155
python3 -B "$b/compare.py" --page tests/benchmarks/suites/omega-20261226/cleverwasm.json
```

## Paired medians in milliseconds

Each percentage compares the newer median with the earlier median for the same engine. Lower is faster. A dash means no paired observation for that capture. Body counts come from the separate ZX validation process, including when only ZX succeeded.

| Workload | Earlier ZX | Current ZX | Change | Earlier JIT | Current JIT | Change | Entered bodies | Pair status |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| `core/fib` | 38.4522725 | 0.6070060 | -98.4% | 0.6521260 | 0.6541765 | +0.3% | 37 |  |
| `core/sieve` | 5.8821495 | 0.2143405 | -96.4% | 0.0427300 | 0.0454050 | +6.3% | 39 |  |
| `core/sha256` | 1.1506120 | 0.0249555 | -97.8% | 0.0107550 | 0.0109800 | +2.1% | 43 |  |
| `core/crc32` | 2.6299845 | 0.0939500 | -96.4% | 0.4069155 | 0.4151855 | +2.0% | 42 |  |
| `core/quicksort` | 4.9573935 | 0.3209255 | -93.5% | 0.1420650 | 0.1416300 | -0.3% | 42 |  |
| `core/memscan` | 0.9016910 | 0.0261650 | -97.1% | 0.0052100 | 0.0052900 | +1.5% | 42 |  |
| `core/bsearch` | 3.7910915 | 0.3453055 | -90.9% | 0.0898800 | 0.0922505 | +2.6% | 39 |  |
| `core/chacha20` | 0.7266865 | 0.0216400 | -97.0% | 0.0049500 | 0.0050700 | +2.4% | 43 |  |
| `core/matmul_i32` | 1.3157320 | 0.0234900 | -98.2% | 0.0086550 | 0.0088750 | +2.5% | 42 |  |
| `core/json_scan` | 0.2224055 | 0.0068850 | -96.9% | 0.0041600 | 0.0043100 | +3.6% | 43 |  |
| `calls/host-to-wasm` | — | 0.0000400 | — | — | 0.0000300 | — | 3 | New pair |
| `calls/wasm-to-host` | — | 11.8844865 | — | — | 1.7941865 | — | 6 | New pair |
| `compression/as-lz77-codec` | 85.1587020 | 24.8810030 | -70.8% | 0.2779155 | 0.3352110 | +20.6% | 49 |  |
| `compression/brotli-web-roundtrip` | 360.6846735 | 111.5302990 | -69.1% | 0.7974115 | 0.8337970 | +4.6% | 106 |  |
| `compression/flate2-deflate-compress` | 213.2399765 | 59.3062690 | -72.2% | 1.0568270 | 1.0655125 | +0.8% | 65 |  |
| `compression/flate2-deflate-decompress` | 119.5268755 | 40.9609555 | -65.7% | 0.6523960 | 0.6839515 | +4.8% | 58 |  |
| `compression/heatshrink-stream` | 53.0822065 | 18.9336535 | -64.3% | 0.3311760 | 0.3332505 | +0.6% | 57 |  |
| `compression/lz4-compress-text` | 42.4581410 | 10.9137450 | -74.3% | 0.1466500 | 0.1485805 | +1.3% | 49 |  |
| `compression/lz4-decompress-text` | 147.1604685 | 11.6145570 | -92.1% | 1.0601120 | 1.0838780 | +2.2% | 49 |  |
| `compression/lz4-flex-block-codec` | 152.1480870 | 38.2601160 | -74.9% | 0.5183410 | 0.5220910 | +0.7% | 60 |  |
| `compression/lz4-hc-compress` | 49.5114035 | 49.5237025 | +0.025% | 0.1809105 | 0.1838655 | +1.6% | 57 |  |
| `compression/miniz-deflate` | 52.0308135 | 33.4078010 | -35.8% | 0.2214650 | 0.2261060 | +2.1% | 55 |  |
| `compression/miniz-inflate` | 76.6817345 | 25.9391990 | -66.2% | 0.4764310 | 0.4857210 | +1.9% | 58 |  |
| `compression/snap-snappy-codec` | 166.1387855 | 25.9008655 | -84.4% | 0.5237520 | 0.5438860 | +3.8% | 56 |  |
| `compression/tinygo-flate-decompress` | 104.9083345 | 38.0463660 | -63.7% | 0.2782060 | 0.2953855 | +6.2% | 69 |  |
| `compression/zig-huffman-codec` | 317.3057685 | 119.7144330 | -62.3% | 2.2344140 | 2.2699000 | +1.6% | 45 |  |
| `compression/zig-lzss-codec` | 50.0648365 | 6.7709050 | -86.5% | 0.2511655 | 0.2583860 | +2.9% | 43 |  |
| `compute/as-bignum-u128-div` | 197.8746870 | 23.1380540 | -88.3% | 1.7329175 | 1.9321185 | +11.5% | 50 |  |
| `compute/as-bignum-u256` | 31.8478280 | 5.8558775 | -81.6% | 0.2439260 | 0.2470905 | +1.3% | 46 |  |
| `compute/box2d-lite-pendulum` | 102.2784845 | 41.6859770 | -59.2% | 0.5827875 | 0.5923265 | +1.6% | 73 |  |
| `compute/box2d-lite-stack` | 199.8949180 | 82.2890530 | -58.8% | 0.7250680 | 0.7396865 | +2.0% | 72 |  |
| `compute/moonbit-nbody-sim` | 299.5661675 | 267.0401870 | -10.9% | 2.6538045 | 2.9388660 | +10.7% | 61 |  |
| `compute/nalgebra-svd-solve` | — | 100.5519270 | — | — | 0.2923310 | — | 62 | New pair |
| `compute/num-bigint-rsa-modpow` | 938.0020265 | — | — | 5.2922270 | — | — | — | ZX exceeded 15 s |
| `compute/zig-sparse-cg` | 164.9896245 | 103.3523555 | -37.4% | 0.4217105 | 0.4260960 | +1.0% | 55 |  |
| `crypto/aes-gcm-seal-open` | 104.3389605 | 29.2676125 | -71.9% | 1.0009065 | 1.0353475 | +3.4% | 60 |  |
| `crypto/as-sha256-merkle` | 121.1451880 | 36.0578125 | -70.2% | 0.4515555 | 0.4586910 | +1.6% | 47 |  |
| `crypto/blake3-merkle-hash` | 23.9602510 | 9.3383065 | -61.0% | 0.3432005 | 0.3518560 | +2.5% | 58 |  |
| `crypto/chacha20poly1305-aead` | 82.1180750 | 42.5342580 | -48.2% | 0.4902955 | 0.5027610 | +2.5% | 56 |  |
| `crypto/ed25519-dalek-verify` | 376.3027145 | 58.3106170 | -84.5% | 0.9350175 | 0.9378275 | +0.3% | 66 |  |
| `crypto/monocypher-blake2b` | 264.0889835 | 20.2779585 | -92.3% | 0.4311610 | 0.4313160 | +0.036% | 48 |  |
| `crypto/monocypher-chacha20-poly1305` | 53.5356385 | 12.8103825 | -76.1% | 0.5526260 | 0.6669565 | +20.7% | 49 |  |
| `crypto/monocypher-ed25519` | 237.1942035 | 30.8573580 | -87.0% | 0.6371165 | 0.6385765 | +0.2% | 69 |  |
| `crypto/monocypher-x25519` | 544.3906335 | 95.5297850 | -82.5% | 1.3650390 | 1.4028685 | +2.8% | 56 |  |
| `crypto/moonbit-sha256-hash` | 34.1527705 | 26.2657070 | -23.1% | 0.3595060 | 0.3707860 | +3.1% | 52 |  |
| `crypto/sha2-hmac-verify` | 35.6495510 | 5.6632185 | -84.1% | 0.2573205 | 0.2630505 | +2.2% | 52 |  |
| `crypto/tinygo-sha256-hmac` | 56.9748490 | 23.6376565 | -58.5% | 0.2678750 | 0.2705905 | +1.0% | 77 |  |
| `crypto/xxhash-xxh3` | 103.6003240 | 23.0323445 | -77.8% | 0.1762760 | 0.1808000 | +2.6% | 46 |  |
| `crypto/xxhash-xxh64` | 72.0400040 | 0.8670420 | -98.8% | 0.1368300 | 0.1369505 | +0.1% | 39 |  |
| `crypto/zig-blake3-hash` | 70.3572935 | 16.0057575 | -77.3% | 0.4202210 | 0.4244460 | +1.0% | 54 |  |
| `crypto/zig-chacha20-poly1305` | 221.6929370 | 19.0886395 | -91.4% | 0.7657370 | 0.7705165 | +0.6% | 54 |  |
| `crypto/zig-ed25519-verify` | — | 115.9516840 | — | — | 4.1837600 | — | 60 | New pair |
| `crypto/zig-sha256-hmac` | 63.9268030 | 7.9807140 | -87.5% | 0.3514810 | 0.3523510 | +0.2% | 49 |  |
| `dsp/dr-wav-decode-mix` | 40.3517730 | 9.6910780 | -76.0% | 0.1699455 | 0.1716155 | +1.0% | 77 |  |
| `dsp/kissfft-1d-spectrum` | 196.4064920 | 54.3950880 | -72.3% | 0.5583815 | 0.5637410 | +1.0% | 67 |  |
| `dsp/kissfft-real-stft` | 60.7394660 | 15.9718380 | -73.7% | 0.1740605 | 0.1753160 | +0.7% | 70 |  |
| `dsp/realfft-stft-bins` | 151.6504955 | 36.1608660 | -76.2% | 0.3570760 | 0.3589810 | +0.5% | 99 |  |
| `dsp/rustfft-spectrum` | 118.0768590 | 35.5080285 | -69.9% | 0.3042555 | 0.3078630 | +1.2% | 99 |  |
| `dsp/zig-fft-equalizer` | 165.4664855 | 69.3494760 | -58.1% | 0.5563365 | 0.5568610 | +0.1% | 60 |  |
| `edge/httparse-request-batch` | 62.1293985 | 23.2539475 | -62.6% | 0.3130910 | 0.3140230 | +0.3% | 45 |  |
| `edge/minijinja-template-render` | — | 36.9077135 | — | — | 0.1809065 | — | 194 | New pair |
| `edge/tinygo-http-headers` | 215.0900440 | 75.2027985 | -65.0% | 0.9727020 | 1.0568025 | +8.6% | 77 |  |
| `edge/tinygo-url-parse` | 68.2594880 | 25.2783800 | -63.0% | 0.2331705 | 0.2573100 | +10.4% | 74 |  |
| `engines/as-btree-index` | 233.6029830 | 55.5979470 | -76.2% | 1.7518330 | 1.7680290 | +0.9% | 52 |  |
| `engines/lua-json-parser` | 1381.6183590 | 454.8291345 | -67.1% | 2.9548320 | 2.9776490 | +0.8% | 278 |  |
| `engines/lua-nbody-sim` | 1289.5556865 | 421.6924890 | -67.3% | 2.3000600 | 2.2858040 | -0.6% | 257 |  |
| `engines/lua-table-sort` | 714.0054340 | 237.1511245 | -66.8% | 1.4789030 | 1.4492990 | -2.0% | 241 |  |
| `engines/moonbit-bst-map` | 94.1860415 | 18.4568705 | -80.4% | 0.9358710 | 0.9766620 | +4.4% | 54 |  |
| `engines/moonbit-bytecode-vm` | 160.2061750 | 61.1481740 | -61.8% | 1.2603525 | 1.3071480 | +3.7% | 52 |  |
| `engines/petgraph-dijkstra-scc` | 172.8056410 | 81.1674465 | -53.0% | 0.7073310 | 0.7151040 | +1.1% | 62 |  |
| `engines/roaring-bitmap-query` | 190.7421025 | 51.0532920 | -73.2% | 1.3489520 | 1.3517430 | +0.2% | 64 |  |
| `graphics/as-raytracer-bvh` | 25.2674630 | 10.3473305 | -59.0% | 0.0678305 | 0.0675060 | -0.5% | 52 |  |
| `graphics/earcut-triangulate` | 64.7378020 | 22.8894765 | -64.6% | 0.2541555 | 0.2561470 | +0.8% | 75 |  |
| `graphics/kurbo-bezier-flatten` | 9.0730240 | 5.2970460 | -41.6% | 0.1198955 | 0.1210805 | +1.0% | 60 |  |
| `graphics/lodepng-decode` | 148.9437615 | 72.0135155 | -51.7% | 1.0190920 | 1.0238010 | +0.5% | 83 |  |
| `graphics/lodepng-encode` | 185.6177360 | 151.9639865 | -18.1% | 1.1976570 | 1.1899915 | -0.6% | 74 |  |
| `graphics/lyon-path-tessellate` | — | 33.1365665 | — | — | 0.1523705 | — | 91 | New pair |
| `graphics/meshoptimizer-simplify` | 275.8020600 | 112.6827970 | -59.1% | 0.5878815 | 0.5964230 | +1.5% | 72 |  |
| `graphics/meshoptimizer-vertex-cache` | 120.7747885 | 77.2370470 | -36.0% | 0.5302760 | 0.5249830 | -1.0% | 71 |  |
| `graphics/moonbit-raytracer` | 27.8839660 | 13.3984045 | -51.9% | 0.0970750 | 0.1139350 | +17.4% | 64 |  |
| `graphics/png-encode-decode` | 59.9415230 | 13.9778955 | -76.7% | 0.2534600 | 0.2550560 | +0.6% | 92 |  |
| `graphics/qoi-encode-decode` | 116.0919035 | 39.5332045 | -65.9% | 0.8864965 | 0.8931140 | +0.7% | 51 |  |
| `graphics/rstar-spatial-knn` | 287.9390040 | 104.8755135 | -63.6% | 0.4531960 | 0.4463775 | -1.5% | 80 |  |
| `graphics/stb-dxt-compress` | 23.9406280 | 9.2188265 | -61.5% | 0.1009955 | 0.1013455 | +0.3% | 55 |  |
| `graphics/stb-image-decode-png` | 112.5415200 | 53.9387895 | -52.1% | 0.7743465 | 0.7790090 | +0.6% | 63 |  |
| `graphics/stb-image-resize` | 350.1851380 | 200.3265300 | -42.8% | 1.0611925 | 1.0672305 | +0.6% | 67 |  |
| `graphics/stb-perlin-terrain` | 64.9197230 | 32.5712425 | -49.8% | 0.2064150 | 0.2059360 | -0.2% | 52 |  |
| `graphics/toojpeg-encode` | 103.7153060 | 46.5873550 | -55.1% | 0.3846210 | 0.3848320 | +0.1% | 56 |  |
| `graphics/zig-qoi-raster` | 112.1253370 | 30.1673215 | -73.1% | 0.5222960 | 0.5246615 | +0.5% | 43 |  |
| `polybench/2mm` | 2.4409145 | 1.4574025 | -40.3% | 0.0087000 | 0.0087450 | +0.5% | 63 |  |
| `polybench/3mm` | 3.2664350 | 2.3774955 | -27.2% | 0.0113850 | 0.0119350 | +4.8% | 63 |  |
| `polybench/adi` | 5.3390710 | 4.6604375 | -12.7% | 0.0524850 | 0.0521050 | -0.7% | 60 |  |
| `polybench/atax` | 6.4885350 | 4.1290545 | -36.4% | 0.0256550 | 0.0257300 | +0.3% | 64 |  |
| `polybench/bicg` | 6.8274160 | 4.4733545 | -34.5% | 0.0466000 | 0.0469100 | +0.7% | 61 |  |
| `polybench/cholesky` | 10.2293560 | 8.0313785 | -21.5% | 0.0393900 | 0.0392550 | -0.3% | 66 |  |
| `polybench/correlation` | 3.0817760 | 1.8169480 | -41.0% | 0.0138700 | 0.0137000 | -1.2% | 65 |  |
| `polybench/covariance` | 3.0202350 | 1.8851690 | -37.6% | 0.0122800 | 0.0131600 | +7.2% | 63 |  |
| `polybench/deriche` | 12.5953650 | 4.9815510 | -60.4% | 0.0593900 | 0.0603000 | +1.5% | 63 |  |
| `polybench/doitgen` | 3.3268955 | 1.5923635 | -52.1% | 0.0123500 | 0.0125950 | +2.0% | 63 |  |
| `polybench/durbin` | 4.6752995 | 2.1002350 | -55.1% | 0.0089750 | 0.0090800 | +1.2% | 64 |  |
| `polybench/fdtd-2d` | 8.3263375 | 5.0078785 | -39.9% | 0.0345350 | 0.0343200 | -0.6% | 63 |  |
| `polybench/floyd-warshall` | 69.0989205 | 24.4984340 | -64.5% | 0.1446550 | 0.1472600 | +1.8% | 63 |  |
| `polybench/gemm` | 3.0041600 | 1.9715245 | -34.4% | 0.0122400 | 0.0123555 | +0.9% | 60 |  |
| `polybench/gemver` | 8.6300400 | 6.1834640 | -28.3% | 0.0345405 | 0.0402400 | +16.5% | 63 |  |
| `polybench/gesummv` | 5.4058295 | 3.3249220 | -38.5% | 0.0322700 | 0.0328750 | +1.9% | 63 |  |
| `polybench/gramschmidt` | 5.2097540 | 2.8042660 | -46.2% | 0.0205900 | 0.0208450 | +1.2% | 63 |  |
| `polybench/heat-3d` | 8.0300340 | 5.1056765 | -36.4% | 0.0323655 | 0.0331250 | +2.3% | 63 |  |
| `polybench/jacobi-1d` | 1.3011920 | 0.9618675 | -26.1% | 0.0049500 | 0.0050400 | +1.8% | 60 |  |
| `polybench/jacobi-2d` | 7.4475280 | 5.3534470 | -28.1% | 0.0179450 | 0.0185900 | +3.6% | 63 |  |
| `polybench/lu` | 12.4899410 | 9.3095045 | -25.5% | 0.0492600 | 0.0488155 | -0.9% | 64 |  |
| `polybench/ludcmp` | 10.1857755 | 8.4606050 | -16.9% | 0.0360750 | 0.0357600 | -0.9% | 64 |  |
| `polybench/mvt` | 6.0163445 | 3.8377435 | -36.2% | 0.0258000 | 0.0262000 | +1.6% | 60 |  |
| `polybench/nussinov` | 11.9146055 | 4.4819350 | -62.4% | 0.0331700 | 0.0335250 | +1.1% | 64 |  |
| `polybench/seidel-2d` | 7.2258270 | 4.5821000 | -36.6% | 0.1333050 | 0.1351555 | +1.4% | 63 |  |
| `polybench/symm` | 2.4414295 | 1.4217480 | -41.8% | 0.0112350 | 0.0114650 | +2.0% | 63 |  |
| `polybench/syr2k` | 3.7261215 | 2.2005150 | -40.9% | 0.0176450 | 0.0179800 | +1.9% | 63 |  |
| `polybench/syrk` | 2.9913895 | 1.6077935 | -46.3% | 0.0139650 | 0.0141100 | +1.0% | 63 |  |
| `polybench/trisolv` | 3.5641260 | 1.9812695 | -44.4% | 0.0119350 | 0.0137900 | +15.5% | 63 |  |
| `polybench/trmm` | 1.7907985 | 0.9905825 | -44.7% | 0.0084950 | 0.0088150 | +3.8% | 63 |  |
| `serialization/as-base64-codec` | 113.8295955 | 34.6371920 | -69.6% | 0.4726955 | 0.4893810 | +3.5% | 52 |  |
| `serialization/assemblyscript-json-parse` | 83.1305850 | 28.6526190 | -65.5% | 0.3209450 | 0.3201110 | -0.3% | 81 |  |
| `serialization/base64-jwt-codec` | 364.5903605 | 74.3127260 | -79.6% | 1.1698525 | 1.1661650 | -0.3% | 52 |  |
| `serialization/ciborium-cbor-roundtrip` | 136.5911125 | 67.6002380 | -50.5% | 0.3639760 | 0.3654320 | +0.4% | 86 |  |
| `serialization/cjson-twitter-roundtrip` | 199.8821740 | 58.5358885 | -70.7% | 0.4931960 | 0.4949070 | +0.3% | 114 |  |
| `serialization/csv-sales-aggregate` | 35.0513410 | 10.3941875 | -70.3% | 0.1730555 | 0.1768360 | +2.2% | 65 |  |
| `serialization/jsmn-twitter-scan` | 84.3081715 | 49.7715160 | -41.0% | 0.5020510 | 0.5217665 | +3.9% | 41 |  |
| `serialization/json-as-twitter-parse` | 15.7321370 | 6.6618455 | -57.7% | 0.1087155 | 0.1137205 | +4.6% | 67 |  |
| `serialization/json-as-twitter-serialize` | 26.0833230 | 4.1715390 | -84.0% | 0.1531100 | 0.1543260 | +0.8% | 72 |  |
| `serialization/moonbit-json-twitter-parse` | 24.3096355 | 3.6683630 | -84.9% | 0.1228850 | 0.1237105 | +0.7% | 53 |  |
| `serialization/postcard-rpc-codec` | 28.6074285 | 10.5834740 | -63.0% | 0.1461955 | 0.1598250 | +9.3% | 63 |  |
| `serialization/quick-xml-feed-parse` | 94.3041135 | 33.9720710 | -64.0% | 0.4221610 | 0.4217960 | -0.1% | 61 |  |
| `serialization/serde-json-twitter-parse` | 81.9163895 | 26.8937145 | -67.2% | 0.2002260 | 0.2015960 | +0.7% | 85 |  |
| `serialization/serde-json-twitter-serialize` | 42.4571250 | 6.6363185 | -84.4% | 0.2620250 | 0.2736360 | +4.4% | 65 |  |
| `serialization/tinygo-base64-codec` | 59.7581305 | 13.1280325 | -78.0% | 0.2652055 | 0.2688860 | +1.4% | 46 |  |
| `serialization/tinygo-csv-parse` | 51.6567595 | 24.4536265 | -52.7% | 0.1774455 | 0.1873660 | +5.6% | 67 |  |
| `serialization/tinygo-json-twitter-parse` | — | — | — | — | — | — | 112 | JIT compilation incomplete |
| `serialization/toml-manifest-parse` | 672.6298490 | 207.2009615 | -69.2% | 1.3591065 | 1.3535410 | -0.4% | 137 |  |
| `serialization/yyjson-geojson-query` | 96.5262610 | 40.5826060 | -58.0% | 0.0769200 | 0.0776055 | +0.9% | 63 |  |
| `serialization/yyjson-patch-merge` | 84.3089435 | 27.0421625 | -67.9% | 0.1720455 | 0.1732160 | +0.7% | 71 |  |
| `serialization/yyjson-twitter-parse` | 54.2920535 | 21.7806265 | -59.9% | 0.0743050 | 0.1152200 | +55.1% | 62 |  |
| `serialization/yyjson-twitter-serialize` | 51.4022790 | 14.6553875 | -71.5% | 0.1332600 | 0.1335555 | +0.2% | 67 |  |
| `serialization/zig-base64-codec` | 257.0113820 | 18.8869525 | -92.7% | 0.6728265 | 0.6875215 | +2.2% | 43 |  |
| `serialization/zig-csv-columnar` | 109.4798345 | 21.7101895 | -80.2% | 0.5595210 | 0.5777115 | +3.3% | 46 |  |
| `serialization/zig-json-twitter-parse` | 82.9202545 | 19.3877755 | -76.6% | 0.3011355 | 0.3047110 | +1.2% | 70 |  |
| `serialization/zig-json-twitter-serialize` | 80.1478500 | 12.1973025 | -84.8% | 0.4248060 | 0.4361610 | +2.7% | 53 |  |
| `text/aho-corasick-scanner` | 160.1108220 | 41.8668805 | -73.9% | 0.7909415 | 0.8059030 | +1.9% | 86 |  |
| `text/md4c-gfm-tables` | 162.9245235 | 66.2148050 | -59.4% | 0.4595660 | 0.4685015 | +1.9% | 94 |  |
| `text/md4c-markdown-html` | 115.1382870 | 42.6423200 | -63.0% | 0.3089805 | 0.3184210 | +3.1% | 91 |  |
| `text/moonbit-csv-agg` | 23.4140650 | 14.4582430 | -38.2% | 0.1943955 | 0.1829610 | -5.9% | 40 |  |
| `text/moonbit-expr-eval` | 87.2090920 | 10.3957785 | -88.1% | 0.3717560 | 0.3725160 | +0.2% | 58 |  |
| `text/moonbit-markdown-lexer` | 11.4749300 | 7.3102865 | -36.3% | 0.1646255 | 0.1647755 | +0.1% | 40 |  |
| `text/nom-http-log-parser` | 52.1759380 | 26.6126090 | -49.0% | 0.4001805 | 0.5784520 | +44.5% | 62 |  |
| `text/pulldown-cmark-html` | 153.9345185 | 78.3573980 | -49.1% | 0.5772060 | 0.5773975 | +0.033% | 101 |  |
| `text/regex-lite-log-extract` | 771.5977965 | 332.7706445 | -56.9% | 4.3415880 | 4.6534065 | +7.2% | 90 |  |
| `text/similar-text-diff` | 214.7679030 | 104.0009815 | -51.6% | 0.9551770 | 0.9454380 | -1.0% | 80 |  |
| `text/sqlparser-query-ast` | — | 97.1963780 | — | — | 1.9999165 | — | 229 | New pair |
| `text/tinyexpr-formula-eval` | — | 6.5149035 | — | — | 0.0932705 | — | 88 | New pair |
| `text/url-normalize-parse` | 73.4563755 | 20.5379775 | -72.0% | 0.4237110 | 0.4336765 | +2.4% | 90 |  |
| `text/utf-as-decode` | 116.4983195 | 25.6639255 | -78.0% | 0.4091600 | 0.5314015 | +29.9% | 54 |  |
| `text/utf-as-encode` | 116.2956405 | 23.6912940 | -79.6% | 0.5113510 | 0.5173420 | +1.2% | 50 |  |
| `text/wasmparser-module-walk` | — | — | — | — | — | — | — | wasm2c failed |
| `text/zig-uri-parse` | 16.3306125 | 7.7698720 | -52.4% | 0.1108905 | 0.1097255 | -1.1% | 44 |  |
