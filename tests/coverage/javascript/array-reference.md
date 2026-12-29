# Array prototype checks

Run a group from the SDK root with `node tests/coverage/javascript/array-reference.ts search`.
Each line in `array-search.txt` gives the path under `test/built-ins/Array/prototype/`
without `.js`, followed by its successful assertion count on the pinned Node
reference. Test262 still checks each actual value and exception. A count of
zero requires successful completion, including any direct throws on mismatch.

The preflight checks inventory membership and the Test262 pin, reads the
verified archive through `refresh.py` and runs each synchronous file in a
separate process. It fails if a file is missing, requires an unsupported
execution mode, throws unexpectedly or changes its assertion count.

For a stable checkout, pass the same selection to the standard coverage runner.
Only that runner measures ZX, portable and native behavior and checks the
captured inputs before accepting a report. The reference counts never replace
the independent execution in that measurement.

```sh
set -eu
group=search
ids=$(node tests/coverage/javascript/array-reference.ts "$group" --ids)
ZIRAN_COVERAGE_JOBS=1 node tests/coverage/run.ts javascript --only "$ids" \
  --output "$TMPDIR/array-$group.json"
```
