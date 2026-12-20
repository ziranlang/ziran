# Where ZX01 spends bytes

The [saved counts and input hashes](../suites/zx01-instruction-size.json) cover
three small examples and four applications in the SDK checkout. The four apps
contain 563,667 instructions. Their operands take **51.47%** of the files, and
98.59% of those words fit in 16 bits. The count includes immediates, lengths
and indices as well as references to values.

| Whole images, in bytes | Current | Common width | Unsigned LEB128 | Short header |
| --- | ---: | ---: | ---: | ---: |
| Explorer, Kanban, Terminal and Workbook | 9,571,628 | 6,750,680 | 6,784,760 | 5,809,428 |
| Library, Hello and Guest | 3,332 | 2,688 | 2,672 | 2,432 |
| All seven | 9,574,960 | 6,753,368 | 6,787,432 | 5,811,860 |

Only **Current** is a measured file size. The other columns estimate whole
images after changing how instructions are stored. They say nothing about
execution speed. Tiny files can grow. The 132-byte library becomes 136 bytes
in all three models.

The [paired execution study](execution.md) measures two compiler changes on
five workloads using the current reader. It separates stored bytes, transfer
size, register use, loading and execution.

## Why changing one opcode has a small effect

An `add.i32` takes four header bytes and two four-byte operands. There are
57,171 such additions in the four applications. Even if every one could use
just four bytes, that would save at most 457,368 bytes, or 4.78%. Choosing a
common operand width for each instruction across all operations projects a
29.47% saving. A loader experiment would still need to measure decoding,
validation, memory, time to first frame and compressed download size.

## Reproduce the counts

Run from the SDK root with its pinned submodules initialized.

```sh
make -j1 build/ziran-compile
python3 tests/benchmarks/zx01/size.py
```

The benchmark checks each image through `inspect --details`, verifies the
reported digest, walks the [function records](../../../spec/zx-spec/docs/image.md)
and checks the measured boundary of every function. The default check fails if
any saved hash or total differs. Use `--json` to inspect a new measurement.
`--compiler PATH` selects an explicitly built SDK compiler. The check never
runs a guest, emits a new image or changes the accepted format.

## Storage assumptions

Keep the original pools, function metadata, block parameters and instruction
counts. Each proposed encoding adds a four-byte length to each function so a
reader can skip its body. Round every block's instruction payload up to a
multiple of four bytes. There is no padding between instructions.

- **Common width** keeps a four-byte header with eight bits each for opcode
  and type. Two bits select one, two or four bytes for every operand in that
  instruction. The largest operand sets the width. A count of 16,383 or more
  uses the reserved 14-bit value followed by a full four-byte count.
- **Unsigned LEB128** keeps the existing header and extended count. Encode
  every operand independently in groups of seven bits, using one to five bytes.
- **Short header** uses seven opcode bits, five type bits, two width bits and
  two count bits. Counts of three or more follow the header as unsigned LEB128.
  The benchmark rejects an opcode or type outside that header's range.

The sample excludes generated gallery files. They depend on local build state
and often share code. The recorded inputs are available at SDK revision
`eccada2c9b7e9c4ec1d7a133a34086d2c6ceb12b` and its specification pin.

## How much survives compression?

[Storage results](../suites/zx01-storage.json) record the original size and
three experimental layouts for every input above. Run the second benchmark
with the same compiler. The checked snapshot uses zlib 1.3.1.

```sh
python3 tests/benchmarks/zx01/storage.py
```

| Four applications | Stored bytes | Reduction | Gzip bytes | Reduction |
| --- | ---: | ---: | ---: | ---: |
| Current ZX01 | 9,571,628 | — | 2,308,984 | — |
| Common width | 6,750,680 | 29.47% | 2,137,204 | 7.44% |
| Unsigned LEB128 | 6,784,760 | 29.12% | 2,144,167 | 7.14% |
| Short header | 5,809,428 | 39.31% | 2,093,450 | 9.33% |

The second benchmark builds the proposed layouts in memory. It copies the
unmodified sections around each function, prefixes each function body with its
encoded byte length, pads block payloads and updates the total length at byte 8.
For each block it decodes the new instruction stream using the original count
and checks the bytes against the input. The original inspector supplies all
function boundaries. The test includes 88 combinations of operand values and
counts around width transitions. The measured sizes must agree with the
independent arithmetic in `size.py`.

Gzip uses level 9 with zero timestamp, separately per image, before adding
sizes. This compares one transport setting. A different compressor, cache
policy or asset mix can change the result. On the 132-byte library each
proposal costs four extra stored bytes. On Hello the common width saves more
after gzip than the smallest raw layout. The four applications may share
compiled libraries, so their byte-weighted total is no estimate of the average
Ziran app. Use `--json` for a fresh run with your local zlib version.

The packed buffers exist only for measuring storage. No compiler, reader or
runtime accepts them as ZX01. The round trip covers the instruction records,
not a loader, verifier, startup latency or execution speed.

## Can more additions fit in four bytes?

The [distance experiment](../suites/zx01-distances.json) changes how the short
layout names both inputs of binary arithmetic and bit operations 12 through 26.
For the next result `v1000`, `v999` lies zero places back and `v998` lies one
place back. They fit in one byte each. Subtract an input ID from `next ID − 1`
using unsigned 32-bit arithmetic. Applying the same operation again restores
the original ID, including a reference to a later block in file order.
Parameters and non-void results advance the next ID. Counts and immediates keep
their original meaning.

| Four apps | Four-byte adds | Six-byte adds | Whole bytes | gzip level 9 |
| --- | ---: | ---: | ---: | ---: |
| Current ZX01, twelve-byte adds | 0 | 0 | 9,571,628 | 2,308,984 |
| Short header, absolute IDs | 11,239 | 45,932 | 5,809,428 | 2,093,450 |
| Short header, distances | 38,773 | 18,398 | 5,745,876 | 1,953,064 |

Ten bytes are possible when either input needs four bytes. No addition in the
sample needed that width. Each of the 57,171 additions uses twelve bytes today.
The distance model saves 39.97% raw and 15.41% compressed across the four files.
The smaller three examples have no such arithmetic savings. The tiny library
still grows by four bytes. These are measurements of storage alone.

```sh
python3 tests/benchmarks/zx01/distance.py
```

The check validates all seven original hashes, compares the absolute model with
the prior gzip study, reconstructs every block byte for byte in both models and
exercises 64 pairs at value boundaries. The compiler and runtime still use the
published encoding.

## What happens when the reader unpacks the file?

The [C99 codec study](packed/README.md) tests the encoding and measures a
standalone decoder. The [Linux load study](load/README.md) compares complete
reader builds on twelve inputs. It measures the cost of eager decoding,
resident loading, peak memory, four programs and a graphical counter.
The experimental representation stays inside the benchmark.
