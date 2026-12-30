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

The [record](../suites/zx01-production.json) was made from freshly rebuilt
feature-7 sources with compiler `8a8ccebd`,
runtime `c75faf3d` and specification
`02143280`. It records exact input hashes and
compiler bytes. Gzip uses level 9, zlib 1.3.1 and a zero timestamp.

| Image | Bytes | gzip -9 | Instructions |
| --- | ---: | ---: | ---: |
| Explorer | 465,868 | 202,363 | 55,063 |
| Kanban | 1,812,436 | 761,164 | 235,401 |
| Terminal | 850,556 | 403,190 | 120,084 |
| Workbook | 467,680 | 208,434 | 65,294 |
| Four applications | 3,596,540 | 1,575,151 | 475,842 |
| Library, Hello and Guest | 1,924 | 1,091 | 122 |

In the four applications, instructions take 2,617,916 bytes,
or **5.50 bytes per instruction**:

- 951,684 header bytes;
- 158,931 bytes of LEB128 counts for three or more operands;
- 1,507,301 bytes for 1,005,880 operands.

Their operands use one byte in 254,058 instructions, two bytes in
206,371 and four bytes in 15,413. Block padding adds
124,124 bytes. The 5,554 function lengths add
22,216 bytes. Block counts and parameter types take
245,980 bytes, and the other function fields take 111,080.

There are 56,778 `add.i32` instructions. **27,143 take four bytes and
29,635 take six.** None takes ten. An addition takes six bytes when one
input lies 256 or more definitions back. One addition is no estimate of the
average instruction size.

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
