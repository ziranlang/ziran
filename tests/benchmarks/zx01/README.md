# ZX01 image measurements

ZX01 has one instruction encoding: a two-byte header, then every operand at the
width of the widest one. The [specification](../../../spec/zx-spec/docs/image.md#encoding)
defines it. This folder measures the images that the production compiler
writes and the production runtime reads.

## Shipped images

[`production.py`](production.py) measures seven shipped images and compares
them with the [saved record](../suites/zx01-production.json). It reads the
Ziran examples from `website/` and the four apps from `../../kryon/website/`
relative to the SDK. It requires compact encoding and allows the optional
Parents and Lines tables. It reads every function and instruction span from the
production inspector's `--graph` output. The [SDK wire suite](../../zx-image/wire-framing.md)
checks that these spans tile each function exactly. The script then accounts
for every function byte. The check fails if any input hash or total changes.
Use `--json` to record a new measurement.

```sh
make -j1 build/ziran-compile
python3 tests/benchmarks/zx01/production.py
```

The [record](../suites/zx01-production.json) identifies the input images,
compiler binary and repository revisions. Gzip uses level 9, zlib 1.3.1
and a zero timestamp.

| Image | Bytes | gzip -9 | Instructions |
| --- | ---: | ---: | ---: |
| Explorer | 3,332,352 | 1,296,109 | 359,543 |
| Kanban | 1,131,348 | 449,075 | 111,482 |
| Terminal | 723,296 | 400,566 | 59,764 |
| Workbook | 3,878,428 | 1,828,963 | 503,599 |
| Four applications | 9,065,424 | 3,974,713 | 1,034,388 |
| Library, Hello and Guest | 111,000 | 56,269 | 14,380 |

The four applications use 5,774,854 instruction bytes, averaging
**5.58 bytes per instruction**. Headers use 2,068,776 bytes, operand
counts use 416,586 bytes and 2,551,638 operands use 3,289,492 bytes.

Operands use one byte in 768,811 instructions, two in 248,526 and four in
17,051. Block padding adds 319,896 bytes. The 12,512 function lengths
add 50,048 bytes. Block counts and parameter types take 638,102 bytes,
and the other function fields take 250,240.

Of 95,845 `add.i32` instructions, 77,032 take four bytes and 18,813 take six.
None takes ten. An addition takes six bytes when one input lies 256 or more
definitions back.

The [cleanup census](../suites/zx01-graph-cleanup.json) reapplies the shared
SSA pass to all four fresh graphs. Every count is unchanged: the current
compiler has already removed the eligible blocks, parameters and forwarded
values. The census identifies each input by SHA-256.

## Loading on Linux

The [load study](load/README.md) measures eager and resident loading of the
four fresh applications and two matched program images. Its 32 paired runs
per mode and cache condition record 768 samples, including peak memory.
The separate [Uxn comparison](uxn/README.md) runs equivalent arithmetic
programs in the actual Uxn and ZX01 hosts.
