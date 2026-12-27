# Kova kjq comparison

The [pinned Kova archive](https://github.com/kovalang-org/kova/blob/a87368788c7b9ce06e9c97bafcc8ffee9ce283d9/bench/results/build-vs-run/kjq.json.gz) supplies 38 cases. `kova.py` keeps their names, argument vectors, stdin and invocation counts in archive order. `--verify` checks the compressed SHA-256 and compares each record with the downloaded archive. Other runs work offline.

Run from the checkout with Python 3.10+, jq and the native Ziran build tools.

```sh
python3 tests/benchmarks/jq/kova.py --verify --list
python3 tests/benchmarks/jq/kova.py
python3 tests/benchmarks/jq/kova.py --size 64 --mode materialized
python3 tests/benchmarks/jq/kova.py --case zq-tiny --original --rounds 5 --kjq /path/to/kjq
```

## What runs

| Cases | Count | Default input |
| --- | ---: | --- |
| `upto` through `str-slice` | 27 | Original filters with scalar input 32. Tree depth is capped at 6, `ack` at 2 and `range-prop` at 12. |
| `zq-tiny` | 1 | Original [tiny.json](https://github.com/Enriquefft/zq/blob/794f544380df7be5ffae9ac192dbfffd5392580c/benchmarks/data/tiny.json) and `.a`. |
| `empty` | 1 | Adapted. Native reads one JSON null for jq's `-n`. |
| `blood-array` | 1 | Synthetic array of 32 integer IDs with rotating HTTP statuses. Compare numeric JSON output. |
| `bf-fib`, `defs` | 2 | Unsupported external programs and fixtures. |
| Four remaining `zq-*` and two remaining `blood-*` | 6 | Synthetic JSON Lines records spanning the original thresholds. Compare JSON values, including strings for `blood-levels`. |

`--size` sets the local scalar and synthetic row count (1–256). `--original` restores the recorded numeric stdin and skips synthetic data. It requires explicit `--case` selections because some original workloads use substantial memory. Repeat `--case` to select multiple names. The original label describes the filter and input only. Each invocation uses one local process per engine, independent of the archive's batching, builds and published timings.

## Reading the results

The harness builds `filter.ts` once. It checks ordered JSON outputs against local `jq -c`, including types and decimal values. Recognized native rejections and unavailable fixtures count as unsupported. Unexpected exits, timeouts (five seconds per process), malformed output and mismatches count as failures and cause a nonzero exit. Optional kjq joins the comparison on native-supported cases. After one untimed check, `--rounds` rotates launch order and reports launch-to-exit medians including file I/O and output capture. Each timed output must still match.

Local parity checks with jq 1.7 and kjq 0.1.1 at the default size passed 36 cases with zero failures. These included one original, 27 scaled, one adapted, one synthetic array and six synthetic JSON Lines inputs. `bf-fib` and `defs` require external programs and remain unsupported. These counts measure output agreement on bounded inputs. They do not establish a full-size performance result.

A separate fused run matched jq and kjq on eight original inputs, including five ranges of 1,048,576 elements. Run it with

```sh
python3 tests/benchmarks/jq/kova.py --kjq /path/to/kjq --original \
  --case reduce-update --case reduce --case cumsum \
  --case last --case reverse --case min-max --case tree-flatten --case zq-tiny
```

The original `group-by` workload also passed against jq 1.7. For 1,048,576
integers grouped by remainder modulo two, the local median over three timed
runs was 674.854 ms for Ziran fused and 1,144.672 ms for jq. This comparison
covers one filter and includes process startup. Reproduce it with
`python3 tests/benchmarks/jq/kova.py --original --case group-by --rounds 3`.
