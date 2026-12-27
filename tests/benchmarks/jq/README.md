# jq filter workloads

Run `python3 tests/benchmarks/jq/run.py --kjq /path/to/kjq` from the checkout.
Requires jq. Omit `--kjq` for a jq-only reference. `--rounds 0` checks parity only.
The native build runs the same TypeScript evaluator in two modes. Fusing `map`
with a following reduction avoids storing and traversing the mapped results.
`length` and `map(.n)` are controls with identical execution in both modes.

This benchmark accepts one JSON document, simple ASCII field paths, array
`length`, numeric `add` with nulls, `map(path)` and `map(select(path))` in
pipelines. It measures a subset, not jq language conformance. It uses Ziran's
JSON and process support. No external jq code is linked. The harness compares
parsed outputs against jq on every run, preserving array order and JSON types.
Each workload gets one untimed check, then rotating launch order. Medians
include process startup, file input, evaluation and output capture.

## Local sample

Linux x86-64, jq 1.7, [kjq 0.1.1](https://github.com/kovalang-org/kjq/releases/tag/v0.1.1),
10,000 rows, seven measured runs. Times in milliseconds. These generated inputs
are independent of Kova's published 38-workload comparison.

| Filter | jq | kjq | Ziran materialized | Ziran fused |
| --- | ---: | ---: | ---: | ---: |
| `length` | 6.896 | 1.629 | 5.740 | 5.992 |
| `map(.n)` | 8.424 | 2.572 | 17.070 | 18.593 |
| `map(.n) \| add` | 9.661 | 2.184 | 18.467 | 15.722 |
| `map(select(.ok)) \| length` | 10.149 | 2.451 | 17.556 | 14.973 |
