# Shared core work counts on Omega

The coordinator reported `npm run check:core` failures for math and time using the [updated core runner](https://git.waozi.xyz/ziran/ziran/commit/93b2c4c217f8db38f6b806ffb2396aa0b145e11a). These are Python client work budgets, separate from the LÖVE timings. The runner allows a 20% increase for each counter independently.

A focused local check reproduced the failures. Both [math](../../core/clients/math.py) and [time](../../core/clients/time.py) matched all 16 output lines against the [recorded baseline](../../../../site/assets/core-results.json). The [profile](core-counts.json) includes image and tool digests and the ten most frequently entered image functions. Neither client executed a compiled function body. The counters include startup and module initialization.

| Client | Counter | Baseline | Measured | Change | Budget |
| --- | --- | ---: | ---: | ---: | --- |
| math | `allocated_objects` | 19,602 | 27,407 | +39.82% | Over |
| math | `accounted_bytes` | 2,210,414 | 3,917,589 | +77.23% | Over |
| math | `interpreted` | 5,793 | 4,719 | -18.54% | Within |
| time | `allocated_objects` | 6,760 | 23,897 | +253.51% | Over |
| time | `accounted_bytes` | 772,360 | 3,667,119 | +374.79% | Over |
| time | `interpreted` | 1,551 | 7,155 | +361.32% | Over |

The math client computes 16 determinants. Its interpreted calls fell while allocations rose. The time client computes 16 date ordinals and weekdays. Its profile includes 456 calls each to `to_primitive`, `property_key` and `has_own`. The counts identify work to investigate and cannot establish which change caused the regression.

Each client was built once with `build/ziran-compile build <client> --target zx` and run once using `build/ziran-run` with `ZIRAN_HEAP_PROFILE` and `ZIRAN_EXECUTION_PROFILE`. This used the core runner’s image and counter readers and compared stdout byte for byte. The compiler, runner, native provider, baseline, two runner scripts and client hashes matched before and after. The working tree had local changes. This focused check collected no comparison timings. The baseline and limits are unchanged.
