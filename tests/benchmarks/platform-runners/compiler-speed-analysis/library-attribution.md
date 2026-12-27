# Compiler and libc CPU attribution

These are unscored interrupted-PC diagnostics from the unchanged production compiler `377b402b9e12bb31fa495854b25f726f88640ee1`, executable SHA-256 `255edc5d96d521f9cc162d23ba2d8a54cd8f526786655e3ed7fe7cea2e0972fb`. They establish no speedup. `hotspots-with-libraries.json` retains one fresh-process capture each for Breeze and Practice, raw PCs, executable ranges, load bases, object hashes and symbol offsets. The compiler and entry hashes match before and after; transitive source inputs are not frozen. A single observation does not test repeat image stability or reproduce an earlier timing image.

## Loaded-object accounting

The diagnostic helper records executable ELF PT_LOAD segments at process startup and exit, outside the signal handler. The signal handler writes only the interrupted PC. Object lookup uses half-open executable ranges and ELF load bases; non-PIE images have base zero. A PC in multiple distinct object inventories remains ambiguous. Objects loaded and unloaded between both inventories may remain unmapped. Counts are conserved, including unresolved samples.

The Linux ITIMER_PROF request is 1000 microseconds, with an effective interval dependent on the kernel. These are flat sampled PCs rather than inclusive stacks. Optimizer inlining can place several phases under one ordinary symbol. Constructor, inspection, symbolization and dependency installation are not sampled compilation work. No stack bytes, arguments or locals are retained.

| Capture | All samples | Compiler | libc | Unmapped or ambiguous object |
|---|---:|---:|---:|---:|
| Breeze | 446 | 332 | 114 | 0 |
| Practice | 192 | 127 | 65 | 0 |

Before debug data, only 13 external samples had a unique exported-function range, eight had multiple aliases, and 158 remained unresolved. Nearest-symbol hints such as `_dl_mcount_wrapper` do not identify a function and are explicitly excluded from attribution. Exported aliases retain every candidate name and offset even when addr2line reports a positive source line.

## Exact libc debug data

`library-debug-attribution.json` maps all 84 distinct sampled libc offsets using Debian debug data with matching build ID `e907bd205d03af51e2d0b55c81ba97353bd2e3f5`. The record includes libc, debug-file and capture SHA-256 values and the exact download URL. The temporary debug file was removed; no library was installed or replaced. The independent reproducer re-downloaded the same exact-build-ID debug data and matched every offset label and all three digests.

| Resolved libc work | Breeze samples | Practice samples |
|---|---:|---:|
| strcmp implementation | 31 | 17 |
| memcpy implementation | 23 | 15 |
| memset implementations | 15 | 8 |
| memcmp implementation | 5 | 3 |
| strlen implementation | 5 | 1 |
| malloc/free internals and allocation | 15 | 8 |
| Other libc work | 20 | 13 |
| Total libc | 114 | 65 |

The formerly unnamed hot offsets `0x175018`, `0x17b9df` and `0x17c0ce` resolve to `__strcmp_evex`, `__memcpy_avx512_unaligned_erms` and `__memset_avx512_unaligned_erms` respectively. This names the actual implementations without establishing their compiler callers. Calling these bytes loader work or claiming an allocator bottleneck from the previous nearest-symbol labels would be incorrect.

The largest ordinary compiler symbol was `held_node` with 21/9 samples. `analyze` had 15/8 and contains inlined work; the rejected liveness experiment established that its liveness fixed point alone costs only a few milliseconds. None of these observations identifies one change that halves compilation. Caller attribution and real full-build controls must precede a production optimization.

## Verification and reproduction

A read-only independent review reconstructed all 638 raw-PC multiplicities, compiler tables and function totals, matched libc's executable segment and exported symbol candidate sets, and confirmed zero object ambiguity. The subsequent fixes derive legacy main-program totals from the same exact executable-object inventory, handle aliases before debug-line hints and test PIE explicitly.

The focused fixture passed executable/library sampling, PIE and non-PIE addressing, both ends of half-open function ranges, aliases with and without positive debug lines, filename:0 rejection, unresolved PCs, overlapping object ranges and sample-count conservation. C99 helper compilation passed `-Wall -Wextra -Werror`; formatting passed. Final fixture and exact-debug reproduction receipt: `08fc21a6d03c7cc3dbf3b80e67022315777c`. Actual app capture receipt: `3bc3210bfd98fff0c47bdd145669c4842897`. It ran at 04:37:38–04:37:50 UTC and this overlap was reported to the editor memory benchmark coordinator.

The retained capture predates the legacy-table consistency and positive-debug alias fixes. Independent reconstruction confirmed its main tables already equal the exact PF_X object tables. The C helper SHA is recorded; the historical capture does not record the Python driver's hash. Future captures record both. These limitations are separate from the exact symbol-offset postprocessing.

Run plain commands through registered desktop_run in the canonical Ziran project. Coordinate real timing windows with other measurements. New capture and output paths are mandatory.

```sh
d=tests/benchmarks/platform-runners/compiler-speed-analysis
python3 -B "$d/sample-hotspots-check.py"
ZIRAN_C99_CACHE=0 python3 -B "$d/sample-hotspots.py" "$d/hotspots-new.json" ../../waozi/breeze/app.tsx ../../waozi/practice/app.tsx --runs 1
python3 -B "$d/resolve-library-pcs.py" "$d/hotspots-new.json" /lib/x86_64-linux-gnu/libc.so.6 "$d/library-debug-new.json"
```

No full compiler suite, CI, release or installation is claimed.
