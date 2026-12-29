# String position and search checks

Run `tests/coverage/javascript/string-coercion.sh --output "$TMPDIR/string-report.json"`
from the SDK root. The script selects 67 runtime files across 14 methods and
uses one JavaScript coverage worker. Test262 revision `e4a5a93b463b02653ce963c58c9fabbfaec528d3`
includes two `charAt` files (`S9.4_A1` and `S9.4_A2`) that throw directly on
mismatch. They contribute no `assert` calls. The other 65 files made 118
counted checks in the independent Node run. A completed report with stable
inputs is required for coverage credit. Never use a partial diagnostic log.

## Focused preparation measurement

The matched selection is the ten `indexOf` tests with the stems
`position-tointeger` and `searchstring-tostring`, each with the bare stem and
`-bigint`, `-errors`, `-toprimitive` and `-wrapped-values`. Seed 262 was used
throughout. Wall times on Omega include Python loading and classifying the
pinned archive and writing the sample, then a fresh Node process reading,
parsing and filtering the JSON. Each row is one observation.

| Selection | Python | Node | Total | Bytes |
| --- | ---: | ---: | ---: | ---: |
| Before filtering in Python | 5.591 s | 0.640 s | 6.231 s | 100,447,814 |
| Filtered in Python, initial | 3.119 s | 0.018 s | 3.137 s | 32,260 |
| Filtered in Python, repeat | 3.798 s | 0.126 s | 3.924 s | 32,260 |

The repeat took 392.4 ms per selected case including fixed startup costs.
Archive validation and classification still cover every file. The separate
67-file selection produced 58,850 bytes. These timings exclude reference
execution, freezing, compilation, linking and all three target runs. They do
not establish a 10× end-to-end speedup.
