# jq filter workloads

Run `python3 tests/benchmarks/jq/run.py --kjq /path/to/kjq` from the checkout.
Requires jq. Omit `--kjq` for a jq-only reference. `--rounds 0` checks parity only.
Add `--build-rounds 5` to time five unchanged native builds after a warmup.
Every measured build must report successful LLVM link reuse.
The native build runs the same TypeScript evaluator in two modes. Fusing `map`
with a following reduction avoids storing and traversing the mapped results.
`length` and `map(.n)` are controls with identical execution in both modes.

See [upstream case coverage](coverage.md) and the [38 Kova workloads](kova.md).
The native benchmark parses a filter once per invocation and accepts a single
JSON document or `--jsonl` before the mode for one document per nonblank line.
It supports ordered streams, paths, maps, selection, expressions, object and
array construction, grouping, reductions, updates, destructuring, joins,
interpolation, regular expressions, UTC dates and bounded recursion. General expressions retain their inputs for reuse.
For simple maps, the evaluator builds a plan from the parsed expression and
can combine adjacent projections and a terminal reduction in one pass.
Simple reductions over a stream reuse the accumulator when a fresh array
cannot escape. Expressions that expose earlier snapshots keep separate arrays.
The benchmark uses Ziran's JSON reader, byte buffers and process support.
No external jq code is linked. The harness compares
parsed outputs against jq on every run, preserving array order and JSON types.
Each workload gets one untimed check, then rotating launch order. Medians
include process startup, file input, evaluation and output capture.

## Keyed operations

`min_by` and `max_by` scan once and retain the first minimum and last maximum.
`group_by`, `unique_by` and `sort_by` collect repeated scalar keys in input
order and sort the distinct keys. Composite and exact decimal keys use stable
comparison. Simple projections and arithmetic produce one key per row without
allocating a stream array.

Local launch-to-exit medians in milliseconds with `--rows 20000 --rounds 5`
and jq 1.7. The baseline used the same two generated inputs and five timed
runs before each optimization. Host load varied between runs.

| Filter | Previous fused | Fused | Materialized | jq |
| --- | ---: | ---: | ---: | ---: |
| `min_by(.n), max_by(.n)` | 750.690 | 59.285 | 58.198 | 27.509 |
| `group_by(.n % 2) \| map(length)` | 366.372 | 46.608 | 46.762 | 34.565 |

## Historical sample before the stream evaluator

Linux x86-64, jq 1.7, [kjq 0.1.1](https://github.com/kovalang-org/kjq/releases/tag/v0.1.1),
`--rounds 9 --rows 10000`. Times in milliseconds. The first row uses the
[zq-tiny input](https://github.com/Enriquefft/zq/blob/794f544380df7be5ffae9ac192dbfffd5392580c/benchmarks/data/tiny.json)
and filter from [Kova’s suite](https://github.com/kovalang-org/kova/tree/e3376de2438c704a5ddbf5cb5ab5ef7e31cba1b6/bench/build_vs_run),
timed per launch. Other rows use generated data. These medians cover only the
listed queries and cannot be compared to Kova’s 38-workload geometric mean.

| Filter | jq | kjq | Ziran materialized | Ziran fused |
| --- | ---: | ---: | ---: | ---: |
| `.a` | 3.526 | 1.939 | 8.720 | 7.257 |
| `length` | 11.788 | 3.630 | 12.074 | 10.250 |
| `map(.n)` | 13.670 | 4.089 | 12.212 | 11.514 |
| `map(.n) \| add` | 16.499 | 5.032 | 13.512 | 12.362 |
| `map(select(.ok)) \| length` | 17.880 | 4.627 | 12.304 | 11.990 |
| `map(.ok) \| any` | 12.909 | 4.104 | 11.949 | 11.640 |
| `map(.ok) \| all` | 12.515 | 3.536 | 9.229 | 9.618 |
| `map(select(.ok)) \| map(.n) \| add` | 23.237 | 5.618 | 14.097 | 12.239 |
| `map(.a.n) \| add` | 23.539 | 5.355 | 14.615 | 15.070 |
| `map(.a) \| map(.n) \| add` | 23.747 | 3.935 | 14.109 | 12.948 |
| `map(map(.n))` | 17.081 | 5.164 | 14.663 | 13.913 |

With `ZIRAN_BUILD_JOBS=2` and `--build-rounds 5`, the median unchanged native build took 928.7 ms, including
8 ms for the cached LLVM link. Wall times varied under concurrent machine load.
