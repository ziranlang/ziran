# Object model

[`method-calls.mjs`](method-calls.mjs) times the lowering sites that use the
strict object operations: method calls, construction of a derived class with
`super` reads, and `for…of` iteration. [`proxy-produce.mjs`](proxy-produce.mjs)
is an immer-style producer: a copy-on-write draft behind `get`, `set`, `has`
and `ownKeys` traps, updated field by field over a 10,000-field record for 20
rounds. Every run must print Node's output.

```sh
python3 tests/benchmarks/object-model/run.py --native
```

Compare two toolchains with `--compiler` and `--runner`, one side at a time,
under the Alpha benchmark lock. Results are recorded in
[`suites/object-model.md`](../suites/object-model.md).
