# Shared container scans

The [compiler change](https://git.waozi.xyz/ziran/ziran-compiler/commit/2e5023edc5ee1873b8e4fd0b2b64b3bac3227573) combines record and array discovery, then checks both sets of uses in one traversal. Exported arrays retain the existing escape rules.

The frozen links used `type-layout.py` with `codegen/operand_kinds.h` as the varied header. Other inputs and build configurations matched. All [46 fixtures](scans-fixtures.json) passed on both links. Each app produced one identical image digest across eight alternating fresh pairs and a separate metered pair. Statistics exclude the metered runs. These are source compiles with prepared packages and cold compiler caches, without native host builds. The [first Breeze run](scans-breeze-1.json) was excluded because its inputs changed.

| App | Median elapsed ms before / after | Median CPU ms before / after | Peak RSS MiB before / after | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| [Practice](scans-practice-1.json) | 1539 / 1511 | 1252 / 1306 | 272.6 / 272.4 | 4 of 8 |
| [Breeze](scans-breeze-2.json) | 3040 / 2390 | 2169 / 2159 | 496.0 / 496.3 | 5 of 8 |

Omega was under variable load. Alpha calculated median paired speed ratios of 1.00 and 1.06. Resampling eight pairs with replacement 100,000 times gave broad central 95% intervals of 0.63–1.29 and 0.74–1.46. These measurements establish equivalent outputs but do not establish a repeatable speed or memory improvement.
