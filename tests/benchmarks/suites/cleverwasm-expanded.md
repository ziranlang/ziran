# Eleven additional paired workloads

The eleven additional pairs bring coverage to **76 of 162 inputs**.
On these eleven alone, the geometric mean of ZX01 time divided by cleverWASM
time was **225.21×** for warm medians. The [fixed 65](cleverwasm-returns.md)
are unchanged. The two sets contain different workloads. Each row below
summarizes only its own inputs. Neither compares one set against the other.

| Inputs | First export | Warm median | Warm p95 | Process | ZX01 warm wins | cleverWASM warm wins |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Fixed 65 | 208.81× | 211.93× | 205.20× | 47.23× | 0 | 65 |
| Additional 11 | 319.29× | 225.21× | 218.27× | 124.73× | 0 | 11 |

The [first eleven correctness checks](https://git.waozi.xyz/ziran/ziran/src/commit/a26423d0926ca3dbfe0616202be511997ecb0f8f/plans/zx04/suites/cleverwasm-unpaired.json)
identified eleven workloads that had failed checksums in the original
experiment. We regenerated each C99 source from the exact Wasm bytes and
verified it against its earlier digest. We then rebuilt the packages using
the [same frozen compiler](https://git.waozi.xyz/ziran/ziran/commit/1495e25669ddc76b6d6fc29bfc874e6d106c571e),
SDK and runner as the fixed 65. Each new image returned the expected i32
through eight calls in a separate execution profile before timing began.

| Added workload | ZX01 ms | cleverWASM ms | Warm ratio | Compiled entries | Entered bodies |
| --- | ---: | ---: | ---: | ---: | ---: |
| `compression/lz4-compress-text` | 51.7592 | 0.1468 | 352.60× | 2,313,966 | 26 |
| `compression/lz4-decompress-text` | 177.3930 | 1.0765 | 164.78× | 6,052,856 | 26 |
| `compression/lz4-flex-block-codec` | 178.6689 | 0.5229 | 341.66× | 6,501,157 | 38 |
| `compression/lz4-hc-compress` | 51.9179 | 0.1821 | 285.18× | 925,996 | 36 |
| `compression/miniz-deflate` | 57.0819 | 0.2211 | 258.12× | 58,454 | 35 |
| `compression/miniz-inflate` | 79.6640 | 0.4794 | 166.19× | 153,047 | 38 |
| `compression/zig-huffman-codec` | 382.3376 | 2.2890 | 167.04× | 1,485,046 | 23 |
| `compute/zig-sparse-cg` | 183.6414 | 0.4208 | 436.39× | 164,389 | 13 |
| `crypto/blake3-merkle-hash` | 38.8540 | 0.3438 | 113.00× | 149,381 | 39 |
| `crypto/chacha20poly1305-aead` | 103.4232 | 0.4923 | 210.10× | 1,297,754 | 35 |
| `crypto/sha2-hmac-verify` | 46.6544 | 0.2594 | 179.83× | 21,672 | 31 |

The eleven new profiles recorded 19,123,718 compiled entries and 340
entered bodies. The expanded set recorded 58,934,046 compiled entries and
1,852 entered bodies. Neither set had interpreted entries. Counts include
the guest and C99 adapter and exclude the host. Each body's ID is counted
once per image when entered.

The [raw expanded report](cleverwasm-expanded.json) retains the other 151
rows from the [fixed report](https://git.waozi.xyz/ziran/ziran/src/commit/8d7b0e145efda1da0a73fc9059e61684c6878572/site/assets/cleverwasm-benchmarks-linux.json)
unchanged. The new pairs add 440 warm calls and 264 warmups from 88 fresh
processes. All returned the expected result. The [same timing protocol](../cleverwasm/README.md)
applies to both sets. Among the 86 unpaired inputs, 84 have no measurement
in this campaign and the two interrupted builds remain unknown.

## Correctness and timing coverage

The [21-input checksum report](https://git.waozi.xyz/ziran/ziran/src/commit/ede7efedb36b20904ecf0f127720ba34ac0c0842/plans/zx04/suites/cleverwasm-unpaired.md) and its
[raw execution records](https://git.waozi.xyz/ziran/ziran/src/commit/ede7efedb36b20904ecf0f127720ba34ac0c0842/plans/zx04/suites/cleverwasm-unpaired.json) cover 168 validated calls.
They contain no paired times. The first eleven workloads were rebuilt and
measured here. The other ten remain outside both timing sets. That receipt
uses an earlier compiler. Its SHA-256 is `5198ca50752d0ca25eee57a0db0719c238084cb95d0cdfb00984c3c61791ab48`.

The [separate 40-input audit](cleverwasm-correctness.md) found 34 valid
results and six packaging timeouts. Correctness checks can overlap with
other experiments, so their counts do not add to the 76 paired workloads.
