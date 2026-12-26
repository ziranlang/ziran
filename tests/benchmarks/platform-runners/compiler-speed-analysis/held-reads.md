# Resolve name reads once during held-type propagation

[Compiler change](https://git.waozi.xyz/ziran/ziran-compiler/commit/0afd5f5b1462bbe4610a253d7908519c826c4692) keeps a resolved binding and its narrowing flag for each bound name read. Each visit still checks the current held type, including writes made earlier in that round. Only returns need the enclosing function. Other operations use a single pointer slot. Unbound names and bindings without a source or target cannot propagate a value and need no replay entry. Property and index lookup stays live.

## What changed

The [initial Breeze](held-reads-breeze-before.json) and [Practice](held-reads-practice-before.json) probes found 903,000 and 357,192 name visits, including 67 and 14 type changes in round seven. Ending replay early would lose updates. Those probes used earlier inputs and are excluded from the comparison below.

| Full application | Name resolutions in the read path | Replay block bytes requested | Diagnostic pass CPU, ms |
| --- | ---: | ---: | ---: |
| [Breeze](held-reads-breeze.json) | 903,984 → 112,998 | 4,198,400 → 3,314,288 | 111.252 → 88.853 |
| [Practice](held-reads-practice.json) | 357,312 → 44,664 | 1,640,000 → 1,310,944 | 41.431 → 31.289 |

Both apps eliminated seven of eight rounds of explicit name-read resolution. Other callers of `frontend_resolve` are outside this count. The profile links count changes in each read's type pointer and nullable flag. Both counts matched by kind and round, as did property and index visit counts, convergence flags and round counts. Only 148 unbound name visits per later Breeze round and 51 per Practice round disappeared. Diagnostic CPU is a single instrumented observation per arm. The scratch blocks are freed after propagation. Their 21.1% and 20.1% reductions leave the largest retained arena unchanged at 436.176 and 223.061 MiB.

## Cold builds

Eight alternating pairs of uninstrumented processes per app, in milliseconds and MiB. Wins count lower candidate values out of eight for elapsed, CPU and RSS respectively.

| App | Median elapsed | Median CPU | Median peak RSS | Wins | Maximum elapsed | Maximum RSS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Breeze | 1945.595 → 1849.245 | 1944.226 → 1847.001 | 539.158 → 539.492 | 6 / 5 / 4 | 2542.607 → 2247.432 | 541.031 → 540.316 |
| Practice | 671.476 → 676.745 | 670.834 → 667.150 | 279.119 → 279.248 | 5 / 6 / 5 | 722.373 → 710.589 | 280.680 → 279.949 |

Keep the measured reduction in replay requests and repeated work. Breeze elapsed fell 4.95%. Practice elapsed rose 0.78% and its maximum CPU rose from 704.489 to 709.623 ms. Breeze maximum CPU fell from 2504.660 to 2235.827 ms. Median peak RSS rose 0.06% and 0.05%. These data establish neither a process memory saving nor a uniform speedup. Both Practice arms were below 679.836 ms. Breeze remains above 1691.971 ms. The historical 1.5× goal remains open.

## Checks and reproduction

Both frozen links passed [46 cases](held-reads-fixtures.json), the [calls fixture](held-reads-calls.json) and a [two-alias callback test](held-reads-alias.ts) with [matching images and output](held-reads-alias.json). The shared candidate passed `tests/compiler/held_results.py` with 300 nested forward calls. All 20 accepted images per app passed inspection and matched byte for byte including separate arena and read profiles. No native host build or app run was timed.

The [pair builder](held-lazy.py) rebuilt only the checker from the 5fd63d3 header and the candidate header against the same objects, including concurrent Lua work. The recorded revision is the checkout base. The candidate checker object and both production and arena links were reproduced byte for byte. [Read instrumentation](held-reads.py) lives only in separate profile links. The [cold harness](type-layout.py) checked 3,696 Breeze and 2,147 Practice source paths including local modules and tests, plus references, binaries and installed package hashes. Locked sources were installed before timing. Each build used a fresh compiler cache and output, with C99 caching and compiler profiling disabled. Host load and OS page cache were uncontrolled.

Four rejected series detected edits to React, Practice, Entity or MUI. See `held-reads-*-drift*.json`. In [another rejected run](held-reads-practice-mismatch.json) the last metered image changed after 17 identical images. Both links produced that new hash in the [next attempt](held-reads-practice-drift2.json). The precise cause is unresolved. No rejected row contributes to the results. A separate exploratory attempt to specialize `any` allocation also produced different images and was discarded.

Run `python3 held-reads-review.py` to audit saved rows. To repeat at this revision, build `make -j1 build/ziran-compile` from the SDK root. From this directory with fresh task temporary storage, run `python3 held-reads.py freeze`, then `python3 held-lazy.py fixtures NEW.json`, `python3 held-lazy.py calls NEW.json` and `python3 held-reads.py ACTION NEW.json` for alias, practice and breeze, using distinct unused filenames.
