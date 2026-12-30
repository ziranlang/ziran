# Ordered operand inference

Each call to `frontend_operand_rules` records its own ordered writes during the first traversal. Subsequent rounds revisit the expressions, call parameters, callback elements and signal targets in that order. Record and array updates still run after each round. The compiler can omit constant contributions and destinations that already contain every value kind because the sets only grow. It frees the temporary list at convergence. No inferred type or expression result survives a round in the list.

The union query can stop when all value kinds are present, and the final rule query can stop when both libraries are required. These shortcuts apply only to queries. The binding, escape and validation passes still run.

## Reproduction

Use the compiler revision containing this change in the Ziran checkout, with the installed sources for Breeze and Practice available beside it. Start from an unmodified `codegen/operand_kinds.h`. The diagnostic generator reads the original traversal from compiler commit `f086343` and emits a temporary patch. Its environment switch and counters are absent from production.

```sh
d=tests/benchmarks/platform-runners/compiler-speed-analysis
patch=$(mktemp)
python3 "$d/operand-control.py" > "$patch"
git -C src/compiler apply "$patch"
make -j1 build/ziran-compile
python3 "$d/operand-measure.py" "$TMPDIR/pairs.json.gz"
git -C src/compiler apply -R "$patch"
unlink "$patch"
make -j1 build/ziran-compile
python3 "$d/operand-measure.py" "$TMPDIR/production.json.gz" --production "$TMPDIR/pairs.json.gz"
python3 src/compiler/frontends/typescript/tests/sdk/operand_rounds.py
```

`measure-cold.py` launches a fresh direct compiler with a new XDG directory and the C99 cache disabled. Locked source installation and `inspect` run outside the timer. Pair order alternates. `walk` selects the original traversal and `replay` selects ordered updates. Each compressed JSON file includes the compiler diff, input and binary hashes, raw rows and complete profiles. The driver rejects compiler replacement during a run. It records changes to compiler sources separately because an edit cannot affect the executable already measured. The `operand.mask` counter stores the rule mask plus one.

## Local results

The first capture stopped on a different Practice image in pair 6, with zero-based numbering. `operand-pairs.json.gz` retains all 46 rows, including that rejected pair. The table describes the completed, byte-identical unprofiled pairs before the mismatch. Both diagnostic captures failed their overall stability checks, so these medians are provisional. The same executable ran both arms.

| TSX entry | Pairs | Walk wall ms | Replay wall ms | Walk CPU ms | Replay CPU ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Breeze | 6 | 2457.79 | 2301.84 | 2440.20 | 2300.31 |
| Practice | 6 | 1118.90 | 1015.62 | 1117.40 | 1014.43 |
| React example | 7 | 76.73 | 74.24 | 75.65 | 73.62 |

The initial profile pair took 217.1 and 108.5 ms inside the Breeze fixed point, 119.8 and 27.5 ms for Practice, and 0.035 and 0.031 ms for React, in walk and replay order. The respective round counts were 5, 6 and 2 in both arms. The small React result varied in direction between runs.

`operand-rematch.json.gz` contains fresh `--profiles-only` comparisons after the mismatch. All three walk and replay images matched within their respective pairs. Fixed-point times were 259.2 and 98.6 ms for Breeze, 80.7 and 47.0 ms for Practice, and 0.038 and 0.042 ms for React. The final input check detected a change to `waozi/habits/list/window.ts`. Between the first capture and the rematch, React and JavaScript inputs changed. The new Practice image matched the last walk row of the interrupted run.

`operand-production.json.gz` contains a separate `--standalone` capture after the diagnostic was removed. All images passed inspection. React matched both diagnostic captures. Breeze and Practice differed from the rematch. The recorded inputs changed in `modules/react/native_props.h`, `native_window.h`, `native_access.h` and `waozi/habits/list/window.ts`, so those production images cannot establish equivalence on identical inputs. The two optional capture modes were added in succession after the interrupted run. The manifests record the corresponding driver hashes.

The RSS files record Linux `VmHWM` in KiB sampled every 20 ms from direct build children, in capture order. `operand-rss.json` covers the rejected Practice pair only. `operand-rematch-rss.json` starts at Breeze replay (589440 KiB), followed by Practice walk and replay (318692 and 318440 KiB), then React walk and replay (51248 and 51208 KiB). Sampling may miss the final peak.

Production passed `tests/compiler/operand_rounds.py`, `tests/compiler/operands.py` (2401 cases) and `tests/compiler/typed_numbers.py` (10 typed functions including 3 integer-only functions) against Node. The first two exercise interpreted and native execution.
