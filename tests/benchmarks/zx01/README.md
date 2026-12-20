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
