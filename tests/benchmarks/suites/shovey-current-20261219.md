# Shovey on Linux, 19 December 2026

**ZX01 AOT took 7,529.470 ms to launch, win Classic 1 and exit. Stock LÖVE
11.5 with LuaJIT took 3,260.502 ms.** Ziran took 2.31 times as long. The
[2× target](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/acceptance.md) requires 1,630.251 ms or less for this batch.
The [December 17 result](shovey-current-20261217.md) measured an earlier
ZX04 build. Differences between captures cannot isolate a compiler change.

All 14 launches across seven alternating pairs won in 51 moves and 176
frames with matching checkpoints. The original game runs directly in stock
LÖVE with LuaJIT active. Its bridge loads shared services. The timings include
startup, rendering, audio, saves and shutdown on both sides. The host was a
Ryzen 9 9950X with a private Xvfb display, software GL and ext4 saves.

## Where the time went

| Median in milliseconds | ZX01 AOT | LÖVE |
| --- | ---: | ---: |
| Launch to exit | 7,529.470 | 3,260.502 |
| First completed draw | 3,361.212 | 700.762 |
| Campaign and atlas JSON | 2,422.262 | 17.213 |
| Solve | 2,839.890 | 1,678.372 |
| Move writes | 26.949 | 1,328.001 |
| Launch to exit less move writes | 7,501.713 | 1,904.412 |
| Separate campaign without normal drawing or saves | 46,149.371 | 416.895 |

The parsers account for about 2.405 seconds of the 4.269-second rendered
gap. Sum both JSON spans within each launch before taking medians. The solve
includes move handling and drawing. Subtracting write times per launch is a
diagnostic only. The score includes every write.

Both players won all 176 boards with identical final states in each of seven
campaign pairs. A separate seven-pair instrumented campaign measured actions
at 35,042.552 ms versus 53.769 ms, setup at 4,962.135 ms versus 18.096 ms,
and encoding at 5,111.833 ms versus 14.407 ms. Each phase has its own median.
Actions dominate this workload. The rendered comparison measures a single
level and includes the full game startup.

## Compiled execution

| Source | Linked bodies | Entered bodies | Compiled entries | Interpreted entries |
| --- | ---: | ---: | ---: | ---: |
| Game | 1,095 | 427 | 798,008 | 0 |
| Dependencies | 2,691 | 319 | 59,934,806 | 0 |
| Benchmark | 28 | 28 | 4,499 | 0 |

The separate execution replay counted root-runtime closure entries. Native
host and provider work and unentered bodies are outside this evidence.
`list_item` and `key_of` together ran nearly ten million times. Counts show
where calls repeat. The CPU replay retained 1,799 samples with 5,410 timer
overruns, so precise per-function cost estimates would be unreliable.

## Evidence

The [scored report](https://git.waozi.xyz/ziran/ziran/raw/commit/0d9264aea3b635de4e35a8da72ba0195a4171257/site/assets/shovey-benchmarks-linux.json)
records 26 metrics, all samples, the modified SDK and game checkouts and the
artifact hashes. The [phase report](https://git.waozi.xyz/ziran/ziran/raw/commit/0d9264aea3b635de4e35a8da72ba0195a4171257/site/assets/shovey-phases-linux.json)
references that exact score by SHA-256. The [verification record](shovey-current-20261219-verification.json)
covers 6,029 artifacts. See the [capture and verification instructions](../applications/shovey/README.md).
