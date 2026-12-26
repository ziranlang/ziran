# Property lookup during held-type propagation

Rejected on compiler [ea375dd](https://git.waozi.xyz/ziran/ziran-compiler/commit/ea375dd05a9822c659826109fc87c0fc9d14111a). Practice had zero cache hits, a 9.65% slower median and a higher maximum. Breeze improved by 5.10% at the median. The candidate won eight of sixteen elapsed pairs overall. Both median peak RSS values rose.

The [experiment and raw rows](held-property.rejected.json) retain the checker diff, fixture results and both full applications. The first traversal saved a field declaration for an unbound property read only after member writes began and while its receiver was stable. Replay read the current held value and repeated lookup if the receiver widened. Reads recorded before writes began could never populate the cache. Index access and optional descent remained live.

| App | Median elapsed (ms) | Median CPU (ms) | Median peak RSS (MiB) | Wins (elapsed / CPU / RSS) |
| --- | ---: | ---: | ---: | ---: |
| Breeze | 1643.086 → 1559.361 | 1640.456 → 1556.638 | 513.676 → 514.381 | 5 / 5 / 2 |
| Practice | 682.805 → 748.716 | 681.050 → 747.502 | 270.584 → 270.854 | 3 / 3 / 3 |

Maximum elapsed, CPU and peak RSS changed from 1800.112 to 1829.397 ms, 1798.170 to 1824.736 ms and 514.336 to 515.980 MiB on Breeze. Practice moved from 794.987 to 827.613 ms, 794.126 to 825.514 ms and 271.254 to 271.137 MiB. Largest retained arena usage stayed at 447,949,648 and 230,518,272 bytes respectively.

Separate profile builds checked every cached declaration against a fresh lookup. Breeze skipped 88,336 of 253,591 field searches. Practice still needed all 71,397. Both arms took eight rounds per app. Property visits, optional descents and reads of held fields matched. The late-write fixture exercised eight hits and printed `changed2` and `changed!`. Both links agreed on all 46 differential cases and the calls, alias and optional-field fixtures.

The [pair builder](held-lazy.py) reproduced the production checker object and links before substituting the experimental header in memory. Both frozen links used the same other objects and frontend archives. The shared build changed after freezing. The [cold harness](type-layout.py) checked frozen binaries, references, locked packages and 3,731 Breeze and 2,172 Practice source paths. Each pair alternated order with fresh caches and outputs. Installation, inspection, arena metering and profiling were outside the eight timed pairs per app. All 20 ZX images per app passed inspection and matched byte for byte. Timed diagnostics matched within each app. No native host or application execution was timed. Other builds shared the host, so the measurements do not isolate a causal cost per lookup.
