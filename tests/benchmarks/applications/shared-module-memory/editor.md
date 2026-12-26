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

`python3 -B chart_import.py` exits 1 on ssconvert 1.12.57. Each source has one anchored bar chart. The converter reports an unexpected `a:graphic` and drops the object. ODS and Gnumeric each contain zero charts before either editor opens them. The first failure belongs to Gnumeric's XLSX import path in the external conversion step. `ziran/modules/gnumeric/gnumeric.c` owns native chart access through libspreadsheet, `waozi/werkzeug/host/workbook.ts` brokers guest calls and `kryon/workbook/src/charts.ts` renders them. Chart retention in those consumers remains unverified.
