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
