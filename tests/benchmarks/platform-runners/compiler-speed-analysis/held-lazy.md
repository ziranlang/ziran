# Avoid unused work during held-type propagation

[Caller sampling](gdb-callgraph.md) and [earlier replay profiling](held-results.md) identified repeated held-type visits. In this pass the compiler still walks every recorded operation in order. An object allocates `any` only if a loose property requires that result. Callback parameters share one `any` per visit, allocated at the first unannotated parameter that needs it. A known nongeneric target cannot widen callback parameters or propagate a generic result. For those calls, or where the callee is already loose, the pass no longer searches the argument list for loose values. The pure search stops at the first match elsewhere. The callback and return updates still run.

## Cold app measurements

Eight alternating pairs per app. Each row compares median original → candidate, with the maximum elapsed time also shown. Peak RSS is the compiler child’s high water in MiB. CPU and elapsed are in milliseconds.

| App | Elapsed | CPU | RSS | Maximum elapsed | Elapsed wins |
| --- | ---: | ---: | ---: | ---: | ---: |
| Practice | 1554.802 → 1078.138 | 922.345 → 880.479 | 279.510 → 278.723 | 3309.138 → 1599.495 | 5/8 |
| Breeze | 3205.776 → 2844.703 | 2980.677 → 2626.722 | 542.277 → 537.758 | 5096.958 → 3753.114 | 4/8 |

[Compiler 5fd63d3](https://git.waozi.xyz/ziran/ziran-compiler/commit/5fd63d3040f12c3070d07805b630ce219d6fd0a0) removed 23,512 requests on Breeze and 9,125 on Practice. Separate metered runs show the largest retained arena fell from 440.547 to 435.883 MiB and 224.783 to 222.973 MiB respectively. Both reductions equal exactly 208 bytes per eliminated request. Peak RSS fell in 8/8 Breeze pairs and 5/8 Practice pairs. All 36 accepted images passed inspection and were byte-identical within each app.

Keep the measured allocation reduction. Median cold elapsed fell 11.26% on Breeze and 30.66% on Practice. CPU fell 11.88% and 4.54%. Host CPU and swap pressure fluctuated substantially. With only 9/16 elapsed wins, these timing differences cannot establish a reproducible speedup. Both medians exceed the fixed 1.5× caps.

## Method and limits

The initial freeze detected a Python parser change between builds. [Rejected compiler inputs](held-lazy-input-drift.json) retain both identities. To isolate the pass, `held-lazy.py freeze` streams the original header from compiler 2465546 and recompiles just its sole consumer, check.c, against the same dependencies. The candidate checker object must match the archive member. Both candidate executable links must reproduce the production and metered links byte for byte. The recorded revision identifies the checkout base. The candidate header and a concurrent Python frontend edit were present in the working tree. Only the held-type header differs between the two measured links.

The [cold harness](type-layout.py) uses fresh processes, compiler caches and outputs with profiling and C99 caching disabled. Locked package sources are installed before timing and hashed before and after the series. Each pair checks app and module manifests, external references and binary hashes. The OS page cache was uncontrolled. Eight rejected Breeze runs detected Luxon, date-fns or Routines test edits. Each `held-lazy-breeze-drift*.json` retains all rows through the first mismatch and lists the changed files. Timings include process startup and writing the ZX image. Installation, inspection and the separate allocation-meter pair are excluded. The meter adds 640 KiB of tables. It measures requests and retained arena usage at release. No PSS or whole-process live heap was sampled.

Both links passed [46 differential fixtures](held-lazy-fixtures.json) and the [new calls test](held-lazy-calls.ts), including generic and nongeneric calls, object spread, and callbacks with and without parameters. The calls image and the four output lines [matched](held-lazy-calls.json). The production candidate also passed `tests/compiler/held_results.py` with 300 nested forward calls. No native app or host builds were timed.

Run `python3 held-lazy-review.py` here to audit the saved rows. To repeat on a coordinated checkout, build the current compiler serially, use a fresh task TMPDIR and run `python3 held-lazy.py freeze` here. Then run `python3 held-lazy.py ACTION NEW.json` separately for fixtures, calls, practice and breeze with distinct new files. Remove the task’s temporary type-layout directory after verification.
