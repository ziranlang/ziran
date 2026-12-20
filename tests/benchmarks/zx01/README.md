# ZX01 image measurements

ZX01 has one instruction encoding: a two-byte header, then every operand at the
width of the widest one. The [specification](../../../spec/zx-spec/docs/image.md#encoding)
defines it. This folder measures the images that the production compiler
writes and the production runtime reads.

## Shipped images

[`production.py`](production.py) measures seven shipped images and compares
them with the [saved record](../suites/zx01-production.json). It requires
feature word `1`. It reads every function and instruction span from the
production inspector's `--graph` output. The [SDK wire suite](../../zx-image/wire-framing.md)
checks that these spans tile each function exactly. The script then accounts
for every function byte. The check fails if any input hash or total changes.
Use `--json` to record a new measurement.

```sh
make -j1 build/ziran-compile
python3 tests/benchmarks/zx01/production.py
```

The record was made at SDK `96d84cd14` (compiler `ae5eea1`, runtime `b020183`,
specification `fbbf533`), using gzip level 9 with zlib 1.3.1 and a zero timestamp.

| Image | Bytes | gzip -9 | Instructions |
| --- | ---: | ---: | ---: |
| Explorer | 654,952 | 227,323 | 56,962 |
| Kanban | 2,550,136 | 885,350 | 238,693 |
| Terminal | 1,253,500 | 474,896 | 122,272 |
| Workbook | 653,828 | 237,279 | 67,582 |
| Four applications | 5,112,416 | 1,824,848 | 485,509 |
| Library, Hello and Guest | 2,432 | 1,177 | 140 |

In the four applications, instructions take 2,823,730 bytes, or **5.82 bytes
per instruction**:

- 971,018 header bytes;
- 159,225 bytes of LEB128 counts for three or more operands;
- 1,693,487 bytes for 1,107,157 operands.

Their operands use one byte in 252,824 instructions, two bytes in 217,265
and four bytes in 15,420. Block padding adds 119,330 bytes. The 5,554
function lengths add 22,216 bytes. Block counts and parameter types take
1,311,012 bytes, and the other function fields take 111,080.

There are 56,876 `add.i32` instructions. **26,274 take four bytes and 30,602
take six.** None takes ten. An addition takes six bytes when one input lies
256 or more definitions back. Fewer than half of these additions reach the
four-byte minimum, so one addition is no estimate of the average instruction.

## Loading on Linux

The [load study](load/README.md) times eager and resident loading, peak memory,
four complete workloads and a graphical counter in the production host. Its
control is the pinned word-format host. Both hosts load identical graphs:
[`load/recode.c`](load/recode.c) writes each control image in production bytes
with the production encoder.

## Historical records

These records come from the design study of 2026-12-20. They used the
word-format images of SDK `eccada2c9b7e9c4ec1d7a133a34086d2c6ceb12b` and
benchmark-only code. That code remains at
[commit `0fc762578`](https://git.waozi.xyz/ziran/ziran/src/commit/0fc762578e5d3e5c94d966b8144f658c8b8b6de9/tests/benchmarks/zx01).
The data here is unchanged and describes those inputs only:

- [instruction census](../suites/zx01-instruction-size.json), with input hashes;
- [storage models and gzip](../suites/zx01-storage.json);
- [arithmetic distances](../suites/zx01-distances.json);
- [codec decode timing](packed/README.md) ([data](packed/results.json));
- [patched-reader load timing](load/candidate-results.json);
- the [paired compiler study](execution.md).

For those twelve graphs, the production encoder writes exactly the bytes that
the study recorded for its `Nearby` layout, apart from feature word `1`.
