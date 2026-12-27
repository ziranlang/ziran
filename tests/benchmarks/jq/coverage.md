# Upstream jq case coverage

Run from the Ziran checkout with Python 3.9+ and jq 1.7. The following fetches
all six [jq 1.7 test files](https://github.com/jqlang/jq/tree/jq-1.7/tests)
into a temporary directory. Use trusted fixtures because jq executes the filters.

```sh
(
  corpus=$(mktemp -d) || exit 1
  trap 'rm -rf "$corpus"' EXIT
  for name in base64 jq man manonig onig optional; do
    curl -fsSL "https://raw.githubusercontent.com/jqlang/jq/jq-1.7/tests/$name.test" \
      -o "$corpus/$name.test" || exit 1
  done
  python3 -B tests/benchmarks/jq/coverage.py "$corpus"/*.test
)
```

The runner builds `filter.ts` for native execution using `run.py`. It defaults to
`fused`. Use `--mode materialized` to check the other path, `--verbose` to show
each classification, or pass individual `.test` paths to narrow the run.

Each program counts once, including repeated programs with distinct inputs.
Compile-error records (`%%FAIL` variants) count as unsupported because the CLI
has no compile diagnostic mode. All other records go to the native CLI with
the original input line. Explicit filter grammar and operand type rejections
count as unsupported. A pass requires native output to match both `jq -c` and
the upstream expected JSON stream, including output count, order, types and
exact decimal values. Object key order is ignored. For an explicit runtime
error, the runner also checks the output prefix and diagnostic against jq exit
status 5. The runner sets `LC_ALL=C` so English date fixtures compare consistently.
Other errors, timeouts and
mismatches count as failures and cause exit 1. Unsupported cases alone do not.

## Local results

Linux x86-64, jq 1.7, identical totals in fused and materialized modes.

| File | Pass | Fail | Unsupported | Total |
| --- | ---: | ---: | ---: | ---: |
| base64.test | 7 | 0 | 0 | 7 |
| jq.test | 410 | 0 | 32 | 442 |
| man.test | 222 | 0 | 2 | 224 |
| manonig.test | 17 | 0 | 0 | 17 |
| onig.test | 40 | 0 | 0 | 40 |
| optional.test | 3 | 0 | 0 | 3 |
| **Total** | **699** | **0** | **34** | **733** |

The earlier path and array evaluator passed 40 of the same 733 records.
The current benchmark preserves exact decimal tokens through projections and
compares their significant digits when binary64 values coincide. Arithmetic
uses binary64. Remaining gaps include module imports, compile diagnostics,
builtin introspection and environment access. Patterns use the shared RegExp
engine with jq flag and word-boundary translation. `strptime` accepts the UTC
ISO timestamp format, and `strftime` supports a subset of conversions.
Use trusted inputs. The evaluator materializes many intermediate streams and
limits user-defined function nesting to 128 calls.
