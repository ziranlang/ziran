# Correctness checks for previously unpaired inputs

The original `compression/lz4-compress-text` run returned 561,825,290 instead
of 11,300,133. A fresh package from the frozen compiler and SDK used for the
[65-input comparison](cleverwasm-wide.md) returned the expected value on all
eight calls in one process. Its execution counters recorded 2,374,606 compiled
entries across 27 entered bodies and zero interpreted entries.

The [evidence](cleverwasm-unpaired.json) records the source, Wasm, compiler,
runner, image, native library and execution-counter digests. The package uses
ZX04 and the same frozen runner. The existing harness checks three warmups
and five subsequent calls against the expected i32 before accepting the
execution profile. No benchmark-specific source change was made for this
reproduction.

This is a correctness result. It has no new paired performance measurement
and does not change the published 65 paired or 97 unpaired timing rows. The
remaining previously unpaired inputs remain outside this checkpoint. The two
interrupted builds retain their unknown outcomes.

## Ten more recovered inputs

The next ten original checksum failures also returned their expected i32 on
all eight calls, with compiled guest execution and zero interpreted entries.
Each package uses the same frozen compiler, runner, SDK and harness as the
LZ4 compression check. All saved image and native-library digests were
verified after the run. These checks add correctness evidence only.

| Input | Compiled entries | Entered compiled bodies |
| --- | ---: | ---: |
| `compression/lz4-decompress-text` | 7,535,872 | 27 |
| `compression/lz4-flex-block-codec` | 6,501,157 | 38 |
| `compression/lz4-hc-compress` | 934,236 | 36 |
| `compression/miniz-deflate` | 75,846 | 36 |
| `compression/miniz-inflate` | 171,231 | 39 |
| `compression/zig-huffman-codec` | 1,986,326 | 24 |
| `compute/zig-sparse-cg` | 164,389 | 13 |
| `crypto/blake3-merkle-hash` | 150,101 | 39 |
| `crypto/chacha20poly1305-aead` | 1,297,754 | 35 |
| `crypto/sha2-hmac-verify` | 21,672 | 31 |

That batch brought the receipt to 11 recovered inputs. Their timings were
discarded; the published timing cohort remains unchanged. No interrupted
original build was repeated.

## Next ten recovered inputs

Ten further original checksum failures now return the expected i32 on all
eight validated calls. The frozen compiler, runner, SDK and harness are
unchanged. Each package and execution profile was verified after the run.
These results are correctness evidence only.

| Input | Compiled entries | Entered compiled bodies |
| --- | ---: | ---: |
| `crypto/xxhash-xxh3` | 5,293,588 | 20 |
| `crypto/zig-blake3-hash` | 605,364 | 31 |
| `crypto/zig-chacha20-poly1305` | 4,857,430 | 31 |
| `crypto/zig-sha256-hmac` | 59,252 | 23 |
| `dsp/dr-wav-decode-mix` | 1,041,551 | 40 |
| `dsp/kissfft-real-stft` | 3,009,257 | 33 |
| `dsp/realfft-stft-bins` | 7,102,260 | 66 |
| `dsp/rustfft-spectrum` | 3,707,850 | 64 |
| `edge/tinygo-http-headers` | 1,633,855 | 36 |
| `graphics/as-raytracer-bvh` | 37,293 | 12 |

There are now 21 recovered inputs in this receipt. Timings were discarded,
and the published timing cohort is unchanged. Original interrupted builds
72 and 74 were excluded.
