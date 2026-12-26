# Counter interval columns

Retain compiler `377b402b9e12bb31fa495854b25f726f88640ee1` for the repeatable reduction in counter time and the smaller sparse working set. Full-build results vary across pairs. These measurements establish neither a stable whole-build speedup nor the 2× goal.

## Correctness

The original admission test still counts `(registers + 1) * (blocks + 1)` cells before compaction. Only candidate registers can contribute interval values. Candidate closure covers move and arithmetic inputs. Clears skip excluded columns. Copy chains and write versions remain indexed by register, while the reverse map visits candidates in register order. Synchronous rounds, widening, descent and proof classification are unchanged.

`python3 counter-check.py check` extracts both complete solvers from compiler Git history. The original is `4175bde7ca8b49b90bdedc2e558cc3c24c772e4b`. Its candidate, transfer, join, refinement, propagation and output helpers are independent of the new ones. Both use the encoder's unchanged instruction predicates. `installed` checks the current checkout instead of the pinned candidate. Both passed 15,006 comparisons with AddressSanitizer and UndefinedBehaviorSanitizer. The harness compares admission and every output proof byte including the trailing byte.

- 12,000 generated graphs from `encode-differential.c` exercise backedges, joins, unreachable blocks and multiple entries into cycles.
- 3,000 loops exercise sparse and dense sets, both arithmetic directions, four branch tests, widening, overwritten copy sources, excluded destinations, undefined values and mixed clears.
- Six limit cases include 1,048,575 cells, the exact limit, and rejected larger matrices. Sparse three-block cases keep only the highest two registers eligible.

`counter-scratch.txt` records peak simultaneous heap payload requested by each solver in bytes, including output storage while live. The tracker subtracts pre-existing fixture allocations and excludes its own size headers, allocator metadata, padding, stack and sanitizer overhead. It measures a synthetic limit case separately from compiler process RSS.

| At 1,048,576 original cells | Original bytes | Columns bytes | Change |
| --- | ---: | ---: | ---: |
| Two candidates | 83,099,724 | 11,534,972 | −86.1% |
| All candidates | 76,808,340 | 78,643,068 | +2.4% |

The two register maps cost 1,834,728 extra peak bytes in the dense case after accounting for the released candidate flags and smaller matrix stride. Sparse matrices save 71,564,752 bytes at this boundary. App RSS stayed close in both directions.

## Application measurements

`python3 counter-check.py diagnostic` emits the exact temporary header used for both arms (SHA-256 `780f45b4a1f70c50e4a85c017e0ac982cfd70f52fd9452c595827eed3ac9be3f`). The existing `live-input-measure.py` harness calls the original solver `scalar` with `ZIRAN_INPUT_CONTROL=1` and candidate columns `parallel` with the variable absent. Both run serially in the same diagnostic executable `228d56213b71a6ae85fbac75f0f9a0112b1d314c9c0e925010a5b649653c1c77`. Only solver selection changes. Each build uses a fresh direct process, private XDG cache and disabled C99 cache. OS caches remain warm. Locked source installation and image inspection are outside timing.

The `counter-breeze`, `counter-practice` and `counter-practice-repeat` gzip JSON files retain all samples, manifests, diffs, profiles and hashes. Use `python3 counter-review.py counter-*.json.gz` to print paired differences in order. Each run alternates arm order and brackets the unprofiled pairs with two profiled pairs. Each cell below gives original → columns. Wall and CPU are unprofiled medians in ms. RSS is the median of Linux wait4 peak RSS in KiB. Δ is the median paired difference in ms, columns minus original.

| App | Wall | CPU | Peak RSS | Δ wall / CPU | Faster pairs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Breeze | 2781.18 → 2459.06 | 2774.61 → 2449.67 | 587780 → 587458 | −169.26 / −168.05 | 2/4 |
| Practice | 876.82 → 923.15 | 874.52 → 918.80 | 317304 → 317522 | +46.32 / +44.28 | 1/4 |
| Practice repeat | 1006.07 → 976.62 | 994.02 → 976.00 | 316846 → 317392 | −45.80 / −46.02 | 5/6 |

Breeze included a 1662.58 ms paired slowdown. The initial Practice regression prompted six more pairs, kept separate. The shared host showed substantial variation. No outliers were discarded.

| Profiled encode.counter in ms | Original first / last | Columns first / last |
| --- | ---: | ---: |
| Breeze | 183.81 / 142.44 | 64.46 / 51.22 |
| Practice | 48.58 / 49.30 | 16.59 / 17.20 |
| Practice repeat | 46.27 / 53.59 | 14.93 / 15.39 |

All 40 diagnostic app images matched per app and passed inspection. The rebuilt production compiler `255edc5d96d521f9cc162d23ba2d8a54cd8f526786655e3ed7fe7cea2e0972fb` removed the switch and original solver. Both production app images matched again, with single counter observations of 51.28 and 15.20 ms. `counter-images.py` also verified the original C, Java, JS, Lua, Python, TS, JSX, TSX and HTML fixtures in `languages-final.json`. Each produced identical inspected bytes across both diagnostic arms and production. All captures passed validation.

An independent local rerun against the production header passed all 15,006 sanitizer comparisons and reproduced the heap peaks (desktop receipt `745a6bc5bd64ab42bec651ff8406ec3be1d5`). Independent review also confirmed the 40 app rows, stable image hashes, manifest checks and profile accounting.

`python3 -B tests/benchmarks/platform-runners/compiler-speed-analysis/counter-independent-review.py` independently checks all 40 diagnostic app rows, both production app images, all 27 language images, exact profile accounting and ordered keys, and the direction of every paired counter-phase measurement. It preserves the mixed full-build paired results. Review passed in desktop receipt `ec8d7afe0fb0959f2779fc87e79f29bde303`.
