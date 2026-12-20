# Compact instruction codec, 2026-12-20

This historical record comes from the design study. It measured a standalone
C99 encoder and decoder for the short header before production adopted it.
Production now uses `zx01_encode_instruction` and `zx01_decode_instruction`
in `wire.h`, and the study's codec was removed. On all seven study images, the
production encoder writes the same instruction bytes as this codec did. See
[`../load/recode.c`](../load/recode.c). The codec, its self-test and its
driver remain at
[commit `0fc762578`](https://git.waozi.xyz/ziran/ziran/src/commit/0fc762578e5d3e5c94d966b8144f658c8b8b6de9/tests/benchmarks/zx01/packed).
[`results.json`](results.json) is the unchanged measurement.

The inputs were the word-format images listed in the
[instruction census](../../suites/zx01-instruction-size.json). Every
instruction in them had a four-byte header and four-byte operands. Decoding was
timed on an Intel Core i7-8700 with gcc 15.2 at `-O2`, with the `powersave`
governor, turbo on and one thread. Each value is the median number of
nanoseconds per instruction over 51 rounds, with the 25th and 75th percentiles
in brackets.

| Input | Instructions | Walk | Load | Packed | Packed ÷ load |
| --- | ---: | ---: | ---: | ---: | ---: |
| Library | 1 | 5.56 [5.51–5.67] | 8.04 [7.95–8.16] | 10.11 [10.00–10.27] | 1.26 |
| Hello | 60 | 1.80 [1.80–1.84] | 2.57 [2.56–2.62] | 5.33 [5.31–5.41] | 2.07 |
| Guest | 79 | 1.64 [1.62–1.68] | 2.77 [2.68–2.83] | 5.52 [5.49–5.61] | 1.99 |
| Explorer | 58,512 | 2.22 [2.19–2.25] | 6.39 [6.34–6.50] | 9.93 [9.88–10.05] | 1.55 |
| Kanban | 264,030 | 2.15 [2.12–2.19] | 4.85 [4.78–4.93] | 8.90 [8.86–8.97] | 1.83 |
| Terminal | 152,260 | 2.15 [2.13–2.17] | 5.39 [5.32–5.46] | 9.59 [9.55–9.69] | 1.78 |
| Workbook | 88,865 | 2.29 [2.28–2.30] | 6.55 [6.47–6.63] | 10.09 [10.05–10.23] | 1.54 |
| Library, Hello and Guest | 140 | 1.75 [1.73–1.77] | 2.72 [2.68–2.78] | 5.48 [5.45–5.55] | 2.01 |
| Four applications | 563,667 | 2.19 [2.16–2.20] | 5.43 [5.38–5.47] | 9.40 [9.37–9.46] | 1.73 |

- **Walk** checked every word-format header, extended count and operand span
  in place.
- **Load** made the same checks and copied every word to a host-order buffer.
- **Packed** decoded the compact bytes into the same buffer and rejected
  noncanonical input.

This codec used absolute value IDs. It packed `add.i32 v0, v1` as
`0c 82 00 01`. Production also stores the two inputs of operations 12 through
26 as distances, so the same addition is `0c 82 01 00` after two parameters.
The figures cover the instruction records only, with warm caches. They do not
cover verification, startup or execution, or any reader that executes the
compact bytes directly. The [production load study](../load/README.md) times
complete hosts.
