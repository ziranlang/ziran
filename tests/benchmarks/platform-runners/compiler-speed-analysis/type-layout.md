# Smaller mutable type records

[Compiler change](https://git.waozi.xyz/ziran/ziran-compiler/commit/24655466884dc714fff60a217e89536c53d33cc4) packs nine boolean fields and places the constraint state beside the descriptor mask. The [allocation profile](allocation.md) attributed 51.5 MiB on Breeze and 17.1 MiB on Practice to primitive construction alone. Constructors subsequently mutate names, signatures and other state, so each type keeps its identity and original arena lifetime. On Linux x86-64 the record shrank from 248 to 208 bytes, or 256 to 208 after arena alignment. Numeric view, arity, masks and predicate indices retain their widths.

## Cold source to ZX

Each row summarizes eight alternating pairs. Values are original → compact. Peak RSS is the compiler child's high water from wait4. CPU includes user and system time. Elapsed includes process launch and exit. Max is also nearest-rank p95 for eight observations.

| App | Peak RSS MiB | Median elapsed ms | Median CPU ms | Max elapsed ms | Elapsed wins |
| --- | ---: | ---: | ---: | ---: | ---: |
| Breeze | 560.674 → 543.135 | 2877.344 → 2739.378 | 2806.768 → 2725.298 | 3408.094 → 3652.679 | 5/8 |
| Practice | 286.939 → 280.227 | 1273.784 → 1372.604 | 1211.639 → 1351.185 | 1833.680 → 2255.468 | 3/8 |
| Practice repeat | 287.586 → 281.025 | 1038.287 → 1006.207 | 1006.491 → 1005.452 | 1293.733 → 1473.825 | 2/8 |

RSS fell in all 24 pairs. Retain for memory. Cold timing remains inconclusive on the shared host. The first Practice median regressed 7.76% and CPU rose 11.52%. Repeat elapsed fell 3.09% with almost flat CPU. Breeze elapsed fell 4.79%. All three maxima worsened. These runs do not establish 1.5×.

Separate metered pairs using [the allocation wrapper](allocation.md) show largest arena usage falling 458.192 → 440.420 MiB on Breeze and 231.445 → 224.754 MiB on both Practice runs. Wrapped request totals fell by 15,529,600 and 5,847,280 bytes with unchanged call counts. The meter adds 640 KiB tables and wrapping overhead. Its rows are excluded from timing and peak RSS. These are arena totals at release, not whole-process live heap or PSS. Neither was measured.

## Checks and reproduction

The measured compiler base was 68b3e91. Each private link exactly reproduced its corresponding production binary. Compiler metadata dependencies and tracked frontend source fingerprints agree outside core/source.h. The initial freeze had unequal input hashes and yielded no scored builds. Both sides were rebuilt and relative include paths normalized before the accepted freeze. The first Breeze pair was rejected when benchmarks/moto-habits.py changed. An attempted symlink to installed packages failed dependency resolution. Both failed captures are retained in the drift and symlink journals.

Each build uses a fresh process, empty compiler cache, disabled C99 cache and profiling, fresh output and prepared reference includes. OS pages were uncontrolled. Practice first installed locked dependencies independently before each timer. Breeze and Practice repeat moved the same private installed package directory into each new cache, checking its contents before and after the campaign. App and local module manifests, reference hashes and executable hashes are checked after each pair. All 54 accepted images passed inspect and matched exactly within each app, including both Practice series. Both TSX entries and their resolved dependencies compiled to ZX. No native host timing or individual module body census was taken.

Both frozen builds agree on 46 cases including the new flags fixture. Five images matched and ran against output oracles, seven checks passed and 33 invalid cases produced expected diagnostics. Both rejected main.ts with TS2366. The concurrent TypeScript fix 57589f2 landed before the layout commit. A separate current compiler run passed all 46, including main.ts. Its results are excluded from performance comparisons.

Run `python3 type-layout-review.py` here to audit the saved rows. For a new coordinated comparison run `make -j1 build/ziran-compile` from the SDK root before and after the header change. Run `python3 type-layout.py original` here after the first build and `python3 type-layout.py candidate` after the second in the same fresh task TMPDIR. Then use `python3 type-layout.py fixtures NEW.json`, `python3 type-layout.py current NEW.json` and `python3 type-layout.py APP NEW.json` with distinct new paths, selecting breeze or practice and adding `--shared-packages` for the repeat method. Remove the task's temporary type-layout directory after review.
