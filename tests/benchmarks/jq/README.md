# jq filter workloads

Run `python3 tests/benchmarks/jq/run.py --kjq /path/to/kjq` from the checkout.
Requires jq. Omit `--kjq` for a jq-only reference. `--rounds 0` checks parity only.
Add `--build-rounds 5` to time five unchanged native builds after a warmup.
Every measured build must report successful LLVM link reuse.
The native build runs the same TypeScript evaluator in two modes. Fusing `map`
with a following reduction avoids storing and traversing the mapped results.
`length` and `map(.n)` are controls with identical execution in both modes.

This benchmark accepts one JSON document, simple ASCII field paths, array
`length`, `any`, `all`, numeric `add` with nulls, nested `map` and `map(select(path))` in
pipelines. It measures a subset, not jq language conformance. It uses Ziran's
JSON and process support. No external jq code is linked. The harness compares
parsed outputs against jq on every run, preserving array order and JSON types.
Each workload gets one untimed check, then rotating launch order. Medians
include process startup, file input, evaluation and output capture.

## Local sample

Linux x86-64, jq 1.7, [kjq 0.1.1](https://github.com/kovalang-org/kjq/releases/tag/v0.1.1),
`--rounds 9 --rows 10000`. Times in milliseconds. The first row uses the
[zq-tiny input](https://github.com/Enriquefft/zq/blob/794f544380df7be5ffae9ac192dbfffd5392580c/benchmarks/data/tiny.json)
and filter from [Kova’s suite](https://github.com/kovalang-org/kova/tree/e3376de2438c704a5ddbf5cb5ab5ef7e31cba1b6/bench/build_vs_run),
timed per launch. Other rows use generated data. These medians cover only the
listed queries and cannot be compared to Kova’s 38-workload geometric mean.

| Filter | jq | kjq | Ziran materialized | Ziran fused |
| --- | ---: | ---: | ---: | ---: |
| `.a` | 2.643 | 0.651 | 4.666 | 4.940 |
| `length` | 6.874 | 1.843 | 6.796 | 6.545 |
| `map(.n)` | 9.957 | 2.449 | 8.268 | 8.187 |
| `map(.n) \| add` | 11.171 | 4.113 | 9.048 | 8.841 |
| `map(select(.ok)) \| length` | 9.703 | 2.631 | 8.226 | 7.976 |
| `map(.ok) \| any` | 9.654 | 2.696 | 8.243 | 7.689 |
| `map(.ok) \| all` | 9.283 | 2.709 | 8.230 | 7.645 |
| `map(select(.ok)) \| map(.n) \| add` | 17.538 | 2.971 | 10.280 | 9.058 |
