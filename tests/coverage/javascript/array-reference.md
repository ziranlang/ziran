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

## Selections

| Group | Test262 files | Counted assertions | Behaviors |
| --- | ---: | ---: | --- |
| `search` | 156 | 9,946 | Indexing, predicates, searches and resizing during a callback |
| `copy` | 263 | 2,715 | Copying, filling, slicing, splicing, reversing by copy and replacing by index |
| `reduce` | 392 | 2,936 | Left and right reductions, holes and initial accumulators |
| `iterate` | 696 | 8,535 | Mapping, filtering, callback order, `every` and `some` |
| `structure` | 341 | 9,556 | Sorting, concatenation, flattening, iterators, stack operations and descriptors |

The published inventory listed 1,849 untested `Array.prototype` files at
selection time. Node 26.15.0 failed `concat/arg-length-near-integer-limit.js`
because the poisoned index did not throw as Test262 requires. That file remains
unresolved and has no reference count in these groups. The upstream case,
coverage profile and reference selection are unchanged.
