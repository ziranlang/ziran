# Paired Linux editor measurements

A is standalone Workbook. B is the Workbook guest in Werkzeug. AB and BA reverse launch order. CD and DC are Calculator and Calendar in separate Werkzeug processes. The loader comparison changes only the host's treatment of built-in guest bytes. Both arms own private documents and decoded state. No other process supplies code. A difference here measures private retention and its side effects, never incremental cross-image sharing.

## Protocol

Use the [baseline prerequisites](baseline.md) plus openpyxl. For an experiment only, apply `guest-selector.patch` in a clean `modules/embedded-app` at befe26b, build Werkzeug with `make linux` and keep that one host for both arms. Check the built guest occurs exactly once inside the host. The patch belongs only to the benchmark. Leave external guest buffers on eager loading. Build the standalone image as in the baseline and warm the normal launcher before freezing fingerprints. Run in a fresh results directory. No system caches are flushed.

```sh
cd tests/benchmarks/applications/shared-module-memory
export ZX_EDITOR_OUT="$PWD/results/new-editor"
python3 -B paired.py B 12
python3 -B paired.py AB 12
python3 -B editor_cost.py "$ZX_EDITOR_OUT/B.jsonl" "$ZX_EDITOR_OUT/AB.jsonl"
```

Each pair runs in two fresh private displays. Each editor gets its own generated sheet, profile and temporary storage. ODS and Gnumeric inputs contain 4,097 rows, distinct values, Unicode markers, an error cell, decimal formatting and a second sheet. The converter reports dropping a graphic, so these data cannot establish chart fidelity. The driver checks exported values before launching, after editing and saving, after undo and save, and on exit. It compares the first and last numeric rows plus the other sheet. Document hashes identify file snapshots, not semantic equality across exports.

Use the full pair as the unit of rejection for input changes, abnormal exits, failed interactions, swap, sampling inconsistency or competing editor processes. Preserve all attempts. Loader order is shuffled within launch order using seed 28467. Report eager minus borrowed PSS in KiB, median paired difference and percentile interval from 10,000 paired bootstrap samples. The percentage divides that difference by median eager PSS. Peak here is the maximum combined checkpoint sample through idle, a lower bound. CPU ticks, faults and private dirty memory sum processes present at idle. They omit exited helpers. First frame measures a mapped nonblank window. No tail-latency or GPU claims follow from this sample.

## Inherited pilots

Keep `results/paired` separate. The original B series stopped after nine pairs with a borrowed interaction failure (only RuntimeError recorded). Eight accepted pairs gave 1,241 KiB median idle savings, interval −2,884 to 2,484. CD lost one borrowed attempt to timeout. Its 11 accepted pairs gave 1,478 KiB, interval −172 to 6,494. One accepted CD pair took about eight seconds per borrowed frame. Neither pilot establishes a gain. Calculator and Calendar never edit a spreadsheet.

## Generated sheets on Omega

B alone accepted 11 of 12 pairs. Eager trial 10 failed the frame sampling consistency check. Idle PSS medians were 193,346 and 192,266 KiB. Paired savings were 1,436 KiB (0.743%, interval 371 to 6,468, worst −2,509). Paired private dirty savings were 120 KiB and the candidate used six more CPU ticks at the median. Recalculation and undo intervals crossed zero. These are separate from the small inherited pilot.

## Controls and limits

The measured binary hashes are in each row. The host, guest and standalone image match `results/baseline/pilot-inputs.json`. The primary trials used the restored production compiler `255edc5d96d5` and a newly built `ziran-ui` (`1b3b56033ee9`). The standalone launch warm-up that rebuilt the UI is excluded. The two compilers used in the original baseline and this series differ, so comparisons stay within pairs. Run `python3 -B paired_audit.py` on the checked-in editor logs for independent order, identity, document digest, balance and arithmetic checks.

Omega ran Linux 7.2.12+deb13-amd64 on x86-64 with a powersave governor, 100 ticks per second and ssconvert 1.12.57. During the primary series two ten-second memory pressure samples showed 0.02% and 0.36% some, 0% and 0.18% full. This was a shared machine. A concurrent sanitizer job was active and a compiler diagnostic ran from 04:37:38 to 04:37:50 UTC during pair 1 (zero-based). Unrelated UI processes are counted in `other_ui`. Keep those observations in the primary analysis. They limit timing attribution and may change proportional library costs. No isolated cgroup or continuous power trace was available for these runs.

The first AB campaign in `results/editor` accepted 11 of 12 pairs. A UI rebuild changed the fingerprint during both arms of pair 11, which is excluded. Idle PSS medians were 337,353 and 337,359 KiB. Median paired savings were 1,208 KiB (interval −3,434 to 3,183, worst −14,735). The median of paired differences need not equal the difference of medians. This interrupted series remains exploratory. The standalone and guest bodies were reused from the measured build. The launcher rebuilt only host components.

The separate `results/repeat` series started on UI `738a4333d0ec` and stopped at the second pair when another UI rebuild changed the input. Both attempts remain on disk and neither is pooled with another series. The native Werkzeug broker test built from `tests/workbook-broker.ts` passed in a fresh temporary home. `python3 -B editor_check.py` runs an untimed cross-check using ssconvert and openpyxl. It verifies both sheets, the precision format and all 4,097 rows on each save, then edits the surviving document after the first editor closes. Blank formatting may extend through column IV. Even one unexpected nonblank value in that range fails the check.

## Primary result and decision

`results/stable/AB.jsonl` and its adjacent compressed ledger are the complete campaign. Run `python3 -B paired_audit.py results/stable/AB.jsonl` and `python3 -B editor_cost.py results/stable/AB.jsonl`. All 12 pairs passed with UI `02fd450ea9ee` and the same production compiler. Three trials in each launch order started with each loader. The audit reconciled 323 process rollups. The sanitizer was no longer running. A separate UI process appeared during pair 11, the largest regression. That observation stays in the result. Ten-second memory pressure readings during this series were zero for both some and full.

| Combined metric | Eager median | Borrowed median | Paired saving | 95% interval |
| --- | ---: | ---: | ---: | ---: |
| Recalculation PSS, KiB | 326,613 | 325,273.5 | 1,258 | −232.5 to 3,741.5 |
| Undo and save PSS, KiB | 331,931 | 331,500 | 160 | −1,104.5 to 3,208.5 |
| Idle PSS, KiB | 333,126 | 332,098.5 | 417.5 | −931.5 to 3,536 |
| Idle private dirty, KiB | 247,454 | 246,454 | 1,510 | 108 to 2,552 |
| Sampled peak PSS, KiB | 334,085 | 332,771 | 817.5 | −464.5 to 3,348.5 |
| CPU ticks through idle | 294.5 | 293 | 0.5 | −7 to 4 |

Median first nonblank frame moved from 362.62 to 369.40 ms for standalone and 420.19 to 431.54 ms for Werkzeug. Both paired intervals include zero. The worst pair cost 13,490 KiB more at idle. Private dirty memory decreased, but total idle savings were only 0.125% of the eager median and uncertain. Keep the existing loader. The primary result misses both 5% and 2 MiB. The [overlap estimate](overlap.md) also stops the binding and cross-image mapping route before implementation. No D versus C comparison exists. The [descriptor and rollback checks](resident.md) are controls only.

The original first-call check exceeded its 1,200-second limit. Batching preserved all comparisons and exposed a shared guest trace write on concurrent refusal. After runtime fix `649eaa7` and test update `9d350e461`, `ZX_FIRST_CALL_JOBS=8 python3 -B tests/zx-image/first-call.py` passed on Omega. Of 331,520 comparisons, both readers accepted 42,306 images. The resident reader refused 89,346 during loading and 199,868 at first call, with no disagreements. Both four-thread scenarios passed 200 rounds under ThreadSanitizer. A focused rerun also verified that decoding preserved an existing guest exception. AddressSanitizer leak detection was disabled in this fixture. These checks do not qualify other platforms or tail latency.

The independent audit reproduced the primary idle and private dirty results from all 323 rollups. The untimed editor checks passed in both launch orders under both loaders, including editing, recalculating and saving after the other editor closed. This exercises orderly closure, not termination during a save. The document checks compare generated content only.

## Ordinary document checks on Omega

Run `python3 -B editor_stress.py csv` and `python3 -B editor_stress.py sustained` here with the baseline prerequisites. These private Xvfb runs clear the benchmark selector and use the default loader. They reused standalone `e49ebfcb7f27`, UI `c220eadb30e6`, Werkzeug `06330b8e6005` and guest `97ee0be2c15b` (SHA-256 prefixes). No app or module bodies were rebuilt.

Standalone opened a two-row CSV, changed A1 from 17 to 51, saved and closed. A fresh launch changed A2 from 42 to 63. Both parsed files matched every expected field, including π, a comma and embedded quotes. The guest kept its own Gnumeric file with 29 and 58. CSV coverage is standalone only.

In [100 rounds](results/ordinary-edits.log), two continuously open Gnumeric documents alternated AB and BA edit order. Each save replaced the file and passed independent ssconvert readback of A1 and the doubled result in B1. Final checks after clean closes found 199/398 and 599/1198. Process-tree samples sum private clean and dirty KiB. From round 50 to 100, A went from 93,328 to 93,400 and B from 139,960 to 141,444. Descriptor counts stayed at 20 and 34. This single run covers sustained editing only. Launch cycling and leak qualification remain open.

The original chart diagnostic failed on ssconvert 1.12.57. Each source has one anchored bar chart. The converter reports an unexpected `a:graphic` and drops the object. ODS and Gnumeric each contain zero charts before either editor opens them. The first failure belongs to Gnumeric's XLSX import path in the external conversion step. `ziran/modules/gnumeric/gnumeric.c` owns native chart access through libspreadsheet, `waozi/werkzeug/host/workbook.ts` brokers guest calls and `kryon/workbook/src/charts.ts` renders them. Chart retention in those consumers remains unverified.

## Repeated Linux launches with both editors open

Build Workbook and Werkzeug as in [the baseline](baseline.md), without either benchmark selector. From this folder use a fresh result path and the checkout driver. The driver may refresh its UI binary on launch.

```sh
python3 -B editor_cycles.py results/new-cycles.jsonl 100
python3 -B cycle_report.py results/new-cycles.jsonl
```

Start one standalone Workbook (A) and one Werkzeug (B) on a private Xvfb display. Give each launch its own profile, broker storage and generated Gnumeric file. A opts into snapshot reuse. B uses the normal linked guest. Every four cycles open another A, B, A and B in turn. Close the older instance on the first two cycles and the newer instance on the next two. Check the closed document, edit the surviving peer and read both remaining files independently through ssconvert. Each save must replace the file and produce the expected A1 and doubled B1. After the last B exits, edit A once more and check its file after close.

Each new A must map the original read-only snapshot at offset zero. Match device and inode, require write, grow, shrink and further-seal restrictions and compare the entire sealed file digest with the standalone image after edits. For B require a unique full guest match in the host and a read-only mapping covering that range on the original executable inode. Repeat both checks on survivors. Sharing occurs within each launch path. The two paths must have different backing objects. This test cannot establish a shared decoded body or an OS security boundary.

Each row records surviving process-tree descriptors, threads, mappings and private clean plus dirty KiB in that order. The report groups samples after cycle 20 into windows of 20 cycles, separating renderer builds. Compare only complete windows on the same build. Replacing processes limits the lifetime under observation. These samples complement the [continuous editing run](results/ordinary-edits.log). They cannot exclude slow leaks in a single long-lived editor.

The [interrupted smoke run](results/cycles-smoke.jsonl) rejected a renderer rebuild on cycle three. The rotation test records changes to the observed launcher digest and the renderer of the newest A launch on A cycles and the remaining A on B cycles, verifies each live executable against its launch identity and requires stable app, host and guest files. Driver hashes are sampled between cycles. Use these rows for isolation checks only. Never pool them with timing or savings trials.

The [complete run](results/editor-cycles.jsonl) used freshly built standalone Workbook (`644c52d`) and Werkzeug (`5fd513d`), including its independently built Workbook guest. Across 102 processes and 100 rotations, 203 edits saved and recalculated correctly. Both final closes passed. At cycle 43 a new renderer reused the existing snapshot, exited first and left the prior renderer running. At cycle 45 the new renderer survived. The guest range in `werk` was [26892420, 27528484) in bytes. No guest or standalone image changed.

After warmup A held 22 descriptors and B held 28. In cycles 61–80 and 81–100, A on renderer `975d8eec0b09` had median 74 threads and 1,357 mappings in both windows. Median private memory moved from 79,740 to 79,092 KiB. B had median 77 threads throughout. From cycles 21–40 to 81–100 its median mappings moved from 1,254 to 1,256 and private memory from 129,768 to 131,122 KiB. The ranges overlap. Keep long-lived memory qualification open.

Separately, Linux runner `ba9488a` passed `tests/shared_image.c` and `tests/shared_image_race.c` under both `cc -std=c99 -O2` and `cc -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`. Run each executable in a fresh empty private directory. Each build passed 100 reuse and mismatch cycles and had no split backing in 30 synchronized groups each of 2, 5 and 10 starters. Sanitizers covered these runner controls only.

## Document grants

Use the same builds and private display prerequisites as the rotation test. From `waozi/werkzeug` build the grant test against the same guest embedded in `build/werk`.

```sh
../../ziran/ziran/ziran build tests/workbook-grants.ts --target native -o "$PWD/build/workbook-grants"
```

From this benchmark folder run the grant check.

```sh
python3 -B editor_grants.py
```

The grant test runs standalone Workbook and the ordinary Werkzeug window alongside an instrumented host containing the identical Workbook guest and the native Werkzeug document broker. All three have separate disposable storage. The host exercises the guest's `documentChanged` command. The test sends negative requests directly to that same broker, before and after the standalone editor closes. A guest has no direct path-open operation. Its save operation accepts no destination argument. Both requests with the standalone path must fail, as must a read with a different document ID. Private saves must still succeed. The harness checks file replacement and cell values, the standalone file digest and an edit in the surviving Werkzeug window. This checks broker authority only. It does not restrict same-user host processes or test picker consent.

The [grant run](results/editor-grants.json) with Werkzeug test `97c750d` passed both rounds of denials and private saves. The ordinary Werkzeug editor saved after standalone closed. The standalone document remained byte-identical.

## Long-lived editors

From this folder run `python3 -B editor_lifetime.py --run results/new-lifetime.jsonl` on a fresh path. Omit `--run` to summarize a completed ledger. Use the same builds and private display prerequisites as the rotation test.

The test starts two instances of each editor, verifies their per-app backing identities, closes both original processes and follows the same survivors for 240 rounds. Each round alternates edit order and independently checks both recalculated saves. Every twentieth round waits two seconds, checks process start ticks and revalidates the image mappings and both documents. After closing standalone, it saves once more in Werkzeug. The ledger records descriptors, threads, mappings, private KiB and SwapPss. Elapsed seconds include sending keys and external readback. Exclude swapped samples from memory conclusions. Workbook retains up to 100 undo steps (`kryon/workbook/src/history.ts`). Compare the three complete 40-round windows after round 120 to avoid the initial growth in retained history.

Two startup attempts produced no samples. The first timed out generating a fixture under pressure and the next encountered a missing HTML build header. The [interrupted run](results/editor-lifetime-interrupted.jsonl) completed 13 rounds before a save exceeded the eight-second file replacement wait. The next run allows 30 seconds for replacement during sustained editing and records elapsed time for diagnosis. No edits are retried. This is a memory and correctness check, separate from latency qualification.

The [next attempt](results/editor-lifetime-partial.jsonl) completed 164 rounds. On round 165, the first readback in Werkzeug found 616 and 1232 instead of 6165 and 12330. It stopped before final readback. The original file's final state is unknown. `src/editing.ts` commits each edit to the cell and `src/changes.ts` schedules autosave after 500 ms. A separate controlled run paused after 616, observed that exact intermediate save, typed 5 and verified 6165 and 12330 after explicit save and close.

The [split-input attempt](results/editor-lifetime-timeout.jsonl) completed 79 rounds. It sent Return before sampling the inode and issued Ctrl+S separately. At 6080 in Werkzeug it observed no replacement within 30 seconds. The final cells were not recorded. Neither timeout establishes whether the app saved.

The current test holds the previous file open across input so its inode cannot be reused during the check. It sends keys 30 ms apart. If the first replacement contains a strict numeric prefix with the corresponding recalculated formula, it records the prefix and waits for a further replacement within the same deadline. Only the complete input and correct formula pass. In round 165 it deliberately waits for the 616 autosave in Werkzeug before typing 5 and requiring a second replacement with 6165 and 12330. This deliberate pause is separate from the ledger’s incidental prefixes.

The [completed run](results/editor-lifetime.jsonl) passed 485 explicit edits and saves, the controlled autosave, 12 idle checks and all final readbacks. No other prefix was observed. The longest round-trip per editor was 0.773 s for standalone and 1.765 s for Werkzeug. Neither editor reported swap. The report rejected all three incomplete ledgers.

| Editor | Descriptors | Threads | Maps | Median private KiB 121–160 | 161–200 | 201–240 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Standalone | 22 | 74 | 1,357–1,358 | 87,900 | 88,096 | 87,966 |
| Werkzeug | 28 | 75 | 1,252 | 141,420 | 141,976 | 129,986 |

Neither editor showed sustained growth across these three windows. This single run measures lifetime with sharing enabled. It cannot establish a sharing benefit or exclude slower leaks. Repeat independently before rollout.

## Independent chart fixture

`python3 -B chart_import.py` generates the same data and drawing with the drawing and chart namespaces declared at their respective XML roots. This lets ssconvert 1.12.57 read the embedded graphic. The default timed generator retains the original serialization. Earlier runs only verified cells and sheets.

`python3 -B document_check_test.py` verifies the bar plot and its First!A2:A5 range in the persisted ODS object and Gnumeric graph after another conversion. Changing the range alone to A2:A6 must fail both checks. This covers the fixture and independent readback. A real editor save still needs separate verification.

## X11 text retention and standalone relaunch

Run `python3 -B tests/gpu-ui/run-text.py` from the SDK, then repeat with `--sanitize`. Before `0a6075d4c`, 600 changing values alongside one unchanged label retained 601 masks and 379,000 pixel bytes. The identical capture sequence retained 47 masks and 29,980 pixel bytes after the change. Both optimized and ASan/UBSan runs preserved the label's image identity and the first captured scene. This measures the X11 text mask cache alone. The separate glyph atlas, font metrics, spreadsheet history and allocator also affect process memory.

`python3 -B editor_charts.py AA` here opened two independent ODS sheets in standalone Workbook on private Xvfb, each with 4,097 data rows and a second sheet. [Both processes](results/x11-chart-AA.json) used the same read-only sealed image. Each saved, closed, relaunched while its peer remained open, then saved again. The other file's digest stayed unchanged across every write. Final A1 values 67 and 68, all dependent formulas, error cells, precision formats, markers and the linked bar chart survived. Use `AB` and `BA` for the separate Werkzeug guest in each launch order. These checks inspect persisted data, not visual chart layout.

The [four-save smoke run](results/x11-heap-smoke.jsonl) used the same binaries and exercised two natural idle trims with zero sampled swap. Replay from Werkzeug with `python3 -B benchmarks/workbook-heap.py ../../ziran/tests/benchmarks/applications/shared-module-memory/results/x11-heap-smoke.jsonl`. This verifies instrumentation only. Both checks used the current portable Workbook build, compiler `fa3b597`, runner `7d0e46f`, runtime `fce9087` and Workbook `8c79a89`. These are checkout revisions during a shared development session with concurrent edits. The receipts identify the actual binaries. No timing or whole-process plateau is inferred from these checks.

## Lifetime accounting

`python3 -B editor_lifetime.py FILE.jsonl` now separates the two idle samples from the 38 active private-memory observations per 40 rounds. Earlier tables used all 40. The historical Werkzeug `editor-lifetime-repeat.jsonl` last three standalone active medians are 86,494, 87,280 and 89,326 KiB with idle samples removed. Edit through independent file readback took a median 358 ms standalone and 474.5 ms embedded, with nearest-rank p95 of 458 and 790 ms respectively. This includes key injection, polling, conversion and one deliberate prefix save. It does not isolate recalculation latency.

Warm the renderer before `--run`. New runs reject changed launch binaries, include descendants in swap and combined PSS, and record each editor process's CPU ticks. The maximum of 240 sequential process-tree samples is a lower bound on peak usage. CPU deltas exclude startup, helpers and shutdown. Replay rejects incomplete or decreasing counters and invalid durations. Historical ledgers lack the new PSS and CPU fields and remain separate. Run `python3 -B editor_lifetime_test.py` for the replay checks.

## Workbook-local chart resources on Linux

Gnumeric `44dc65b` (SDK `c48afb119`) keeps the 24 most recent chart renders per workbook. A revision change requires a new render. Only matching sheet, chart, dimensions and identical PNG bytes permit reuse across revisions. ZX retains old immutable resources until runtime disposal. Continually changing chart pixels or revisiting an evicted image can still add resources.

From `modules/gnumeric`, run `python3 -B tests/chart-cache.py` and `ASAN_OPTIONS=detect_leaks=0 python3 -B tests/chart-cache.py --sanitize` with the built SDK runtime and openpyxl. Before the change, two same-size charts returned the same image and 40 unrelated A1 edits appended 40 PNGs. Both updated runs kept two distinct images and added zero resources over 40 edits. Twenty A2 changes and snapshot restores added one distinct image in total. A second workbook retained its own image through 32 size changes and closure of the first workbook. The frequently used image stayed cached and its original bytes survived workbook closure. Leak detection was disabled for the sanitizer run. Resource counts measure this cache behavior only.

The [grant check](results/gnumeric-grants.json) used standalone Workbook `9e34706e`, native Werkzeug `82d6f360` and the same guest `bb57b01c` in the host and probe. The independently built Workbook `guest.zx` also matched that guest byte for byte. `editor_grants.py` rejected path opens, path saves and a foreign document ID before and after standalone exit. Two authorized private replacements and a survivor save passed. An earlier warm-up rebuilt the renderer, and a repeat with a changed compiler was excluded. Run after warming the launcher. The grant check now rejects changes to any recorded binary.

The `provider` in new grant, chart and lifetime records identifies the native spreadsheet library mapped by standalone Workbook. The checks match the loaded executable mapping to its file by device and inode and record the cache key and SHA-256 of its bytes. The chart and lifetime checks reject differing providers across launches. Both the mapped provider `4dba1f77` and the native Werkzeug host contained the new `chart_cache_find` function. The portable images contain the app bodies. These checks do not establish a performance gain or qualify cross-image sharing.

[Workbook first](results/gnumeric-chart-AB.json) passed `editor_charts.py AB` with the same binaries and provider as the grant check. Standalone used the sealed opt-in image, and Werkzeug mapped its embedded guest from the native executable. The two files retained all 4,097 rows, formulas and values, precision format, errors, distinct Unicode markers, second sheets and bar chart ranges. Each editor closed, reopened and saved again while the other remained open. Peer digests stayed unchanged. The final values were 67 and 68 in launch order.

## Undo storage on Linux

Gnumeric `985d9a4` (SDK `af5ead291`) retains the encoded snapshot and releases the serialization stream immediately. Run `sh tests/undo-memory.sh` from `modules/gnumeric` on Linux with glibc. The test saves consecutive changes to A1, keeps the full history, then restores and verifies every A1 in reverse order. `tests/chart-cache.py` also exercises repeated restores including graphs. The chart check passed both normally and under ASan/UBSan with leak detection disabled.

| Undo fixture | Previous buffer allocation | Compact buffer allocation | Reduction |
| --- | ---: | ---: | ---: |
| 100 versions of one row | 205,600 bytes | 165,600 bytes | 19.5% |
| 8 versions of 4,097 rows | 524,352 bytes | 298,688 bytes | 43.0% |

The previous measurement summed glibc usable sizes of the retained `GsfOutputMemory` buffers on the same generated CSV inputs. Encoded totals varied slightly between runs. The larger fixture held 298,657 encoded bytes before the change and 298,651 after. This measures buffers alone. The installed libgsf declares but does not export `gsf_output_memory_steal_bytes`, so each new snapshot briefly needs a second buffer while copying the serialized bytes. Peak memory, complete process lifetime and latency still require separate measurement. The [excluded editor attempts](results/gnumeric-exclusions.jsonl) record changes of inputs and an intermediate autosave read separately from accepted behavior checks.

[Werkzeug first](results/gnumeric-chart-BA.json) passed `editor_charts.py BA` on the same app images and native host. The reverse order used compiler `74fce86e`, renderer `ec437ea9` and standalone spreadsheet provider `a3a976f7` with compact undo storage. The native host had the chart fix and preceded compact undo storage. All hashes were stable within this run. The same independent save, peer digest, chart and relaunch checks passed, with Werkzeug saving 67 and standalone saving 68. The two orders are separate correctness checks. Changed hosts and compilers preclude using them as a performance comparison.

## Linux save and interruption checks

Werkzeug `5df4b73` and the independent repeat at `d2fa765` passed [all four combinations](results/gnumeric-interactions.txt) of `AB` and `BA` with standalone sharing off and on. Run `python3 -B tests/workbook-interactions.py` from Werkzeug. Each case compared two standalone image identities and held the peer in recalculation or serialization while the other editor saved, navigated, copied, undid, redid and pasted. After peer close, readback required the intermediate autosave of 6 and 12 before completing 61 and 122. Reopening and saving 73 preserved the paste at A51. Killing the peer immediately before rename preserved its prior file with 57. The survivor saved 79, and the reopened peer saved 83. The independent control retained 97.

The five launch file digests matched [the Werkzeug-first run](results/gnumeric-chart-BA.json) before and after both runs. The repeat also verified each running executable and checked standalone provider `a3a976f7` on every launch and reopen, including the control. All four cases used the same inputs. `python3 -B editor_stress.py csv` here also passed both saves and reopen, preserving Unicode, a comma and embedded quotes while checking the independent Werkzeug file after each save. The four-save `benchmarks/workbook-heap-compact-smoke.jsonl` at Werkzeug `2309c47` sampled zero swap and two natural idle trims. These are correctness and instrumentation checks. Sustained measurements require the native host rebuilt with compact undo as well.

## Temporary undo buffer cost

A separate glibc check linked `tests/undo-memory.c` with `-Wl,--wrap=g_memdup2`. The wrapper called `__real_g_memdup2`, checked that the destination was distinct, and read `malloc_usable_size` on both live buffers before returning. For each fixture, the high point at a copy was the maximum of all previously retained destination sizes plus the current source and destination sizes. Summing source sizes in the same run gives the cost of retaining each serialization buffer. The 108 calls matched the 108 verified restores.

| Fixture | Largest extra destination | Largest source plus destination | Maximum history buffers during copy | Sum of stream capacities |
| --- | ---: | ---: | ---: | ---: |
| 100 versions of one row | 1,656 | 3,712 | 167,656 | 205,600 |
| 8 versions of 4,097 rows | 37,336 | 102,880 | 364,232 | 524,352 |

All sizes are bytes. The first snapshot costs more during the copy. With the full histories above, even the largest observed overlap used less buffer space than retaining the original streams. Serializer internals, allocator fragmentation, other editor allocations and process peak remain outside this check.

## Compact undo in both Linux editors

Rebuilt Workbook `52c4c0f` with `../../ziran/ziran build .`. Both standalone and guest images matched the previous images byte for byte. After comparing `guest.zx` with `build/workbook.zx.bin`, rebuilt Werkzeug `87af85a` from `linux.tsx` and `tests/workbook-grants.ts` with the native target and compiler `0e3d0cbc`. The [grant receipt](results/compact-grants.json) identifies all outputs. Both native executables contained exactly one matching guest. `method_snapshot` in both the standalone mapped library `28b93180` and the new native host `82171ff7` calls `g_memdup2`, confirming compact snapshot storage from Gnumeric `985d9a4` in each.

`python3 -B editor_grants.py` passed on private Xvfb. The probe denied arbitrary path access and the other document ID, then replaced its own file twice, once with standalone live and once after exit. The standalone file retained its digest. The surviving Werkzeug guest saved 7890 and the recalculated value passed independent readback. This establishes broker behavior for these builds and does not qualify the cross-process memory or latency gates.

## Sustained private edits with compact undo

The [240-round ledger](results/compact-lifetime.jsonl) used the same five launch files and standalone provider as the grant check. Run `python3 -B editor_lifetime.py results/compact-lifetime.jsonl` to replay it. This was an untimed Linux isolation run on one logical CPU at low priority with other work on the machine. It is unsuitable for a latency comparison. The two original processes closed before the sustained edits. Both surviving processes kept their identities and mappings, completed all 480 alternating edits, and passed independent readback. The controlled 616 then 6165 autosave sequence passed. Four initial writes and a final Werkzeug save after standalone exit bring the total to 485 explicit saves.

| Editor | Active private KiB 121–160 | 161–200 | 201–240 | Last two idle samples in KiB |
| --- | ---: | ---: | ---: | ---: |
| Standalone | 86,468 | 87,112 | 87,030 | 78,336 and 78,264 |
| Werkzeug | 128,710 | 129,250 | 129,798 | 116,440 and 115,988 |

Descriptor, thread and mapping counts stayed at 25, 10 and 1,107 for standalone and 28, 11 and 995 for Werkzeug throughout all 240 rounds. No sampled swap. Combined process-tree PSS had median 256,407 KiB and sampled maximum 276,167 KiB. The last standalone active median decreased by 82 KiB from the preceding window. Werkzeug's active median rose 1,088 KiB across these three windows, after a larger earlier decrease. The idle readings fluctuate. A single run cannot distinguish retained objects from allocator effects or establish long-term stability. Check the longer standalone controls and repeat the mixed run before drawing a leak or performance conclusion.

[Workbook first](results/compact-chart-AB.json) and [Werkzeug first](results/compact-chart-BA.json) both passed `editor_charts.py` with compact undo. Each editor saved, closed, relaunched and saved again alongside the other. Peer file digests, 4,097 rows, formulas, formats, Unicode markers, second sheets and linked bar chart ranges passed independent readback. The final values were 67 and 68 in launch order. Both orders used the same five launch files as the lifetime test. The standalone native library had changed to `fb6117d6` before the chart checks, with `method_snapshot` still calling `g_memdup2`. It stayed unchanged across both orders and all relaunches. Treat these results as separate correctness evidence.

## Prompt release of snapshots and ranges

Workbook `ecb183c` reads each undo snapshot's native cell count once. Gnumeric `161fabf` releases the document bytes and clipboard references when the editor discards them. Both the CLI and native executable passed Workbook's `tests/history.ts`. The CLI previously loaded stale C code on a source-only package update. Compiler `227e2a8` includes verified file names and hashes in the cache key for source pins. `tests/compiler/provider_source_pin.py` returned 17, 29 and 17 across an upgrade and rollback with the same package manifest.

The [two standalone editors](results/release-chart-AA.json) used one sealed image and distinct profiles. Both saved their own linked chart document, closed, reopened and saved again while the peer stayed live. Independent readback verified 67 and 68 and each peer file kept its digest. The mapped spreadsheet provider differed from the four-edit allocator check. These are separate correctness checks.

## Updated guest and standalone history

Werkzeug `84f1fa5` embeds the guest from Workbook `ecb183c`. The guest matched `build/workbook.zx.bin` byte for byte. The rebuilt native host and spreadsheet library both expose snapshot and range release. On private Xvfb, [Workbook first](results/release-chart-AB.json), [Werkzeug first](results/release-chart-BA.json), [grants](results/release-grants.json) and [all four interaction cases](results/release-interactions.txt) used the same five launch files and standalone provider `f2b690a2`.

- Both chart orders preserved the peer's file through save, close, reopen and another save. Independent readback verified the 4,097-row documents and final values 67 and 68 in launch order.
- The broker denied arbitrary file access and the foreign document ID before and after standalone exit. Two private replacements passed. The surviving guest saved 7890 and the recalculation passed readback.
- `python3 -B tests/workbook-interactions.py` from Werkzeug passed both launch orders with sharing off and on. The checks covered concurrent recalculation, clipboard paste at A51, undo and redo, intermediate autosave, interruption before rename, survivor save and peer relaunch.

The [first grant check](results/release-grants-initial.json) and [first AB run](results/release-chart-AB-initial.json) used `b2ed926d`. The [first BA attempt](results/release-exclusions.jsonl) detected a provider change on relaunch and was excluded. All three checks were repeated. These are Linux correctness results. The [allocator checks](https://git.waozi.xyz/waozi/werkzeug/commit/abb2048043a72b7a310bcb7de8e930a37d1083e5) exercised four edits per editor. The longer standalone attempt encountered swap at edit 320 and cannot establish sustained memory use or latency.

## Interpreting changes in mixed private memory

`editor_lifetime.py --run` samples each process's `smaps_rollup` once per round for private memory, private dirty memory, PSS and swap. A helper with swap disqualifies its editor. Checks at startup and after each round stop a swapped run early, leaving an incomplete ledger. The report rejects missing or inconsistent dirty readings in new traces. Older traces remain readable without those columns.

The final three columns for each editor show the active median and two idle samples of private dirty KiB in each 40-round window. Compare them with total private memory at the same checkpoints. Clean file pages can become private when another process exits. Dirty pages include more than live heap objects. Use the separate allocator traces to investigate retained allocations.
