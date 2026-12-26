# Native resource memory on Linux

A native program already contains a read-only `zx_image`. The standard native entry point now uses `zx_load_static` for this process-lifetime array. It validates and decodes every function eagerly and borrows only the immutable payloads. Each process owns its program metadata, document, permissions and dynamically appended resources. The generic `zx_load` still copies from caller buffers. The embedded guest loader is unchanged.

## Twelve balanced comparisons

Each arm starts four real Werkzeug processes in sequence on a private X server. Every guest opens a separate generated two-cell Gnumeric document, edits A1, recalculates B1 and saves. Independent ssconvert readback checks both cells on save and after close. Measurements follow one second of idle time at each population. Only the apps count toward combined PSS. No helper was present. This tests a small sheet, with variable system load and warm caches. It does not measure the larger standalone Workbook workload.

| Concurrent windows | Copy median KiB | Static median KiB | Median paired saving KiB | Bootstrap 95% interval KiB | Private dirty saving KiB |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 170,832 | 151,611 | 21,017.5 | 17,622.5–24,136 | 13,460 |
| 2 | 305,090.5 | 272,878.5 | 33,358 | 31,506–37,241 | 26,974 |
| 4 | 566,211 | 505,071 | 61,634 | 59,845.5–63,731 | 53,754 |

Every pair saved memory. Both arms already share clean executable pages on a single inode. The static loader avoids allocating 13,740,656 bytes across 24 resources per app, verified by comparing every resource with the checked copying loader. Skipping copies also avoids touching cold pages. With four processes the read-only executable mappings alone saved a paired 4,968 KiB combined PSS. Other movement includes system-wide mapping pressure. The allocation estimate came from a separate sampled jemalloc profile, excluded from the trials.

At four windows median first nonblank frame across runs changed from 597.16 to 604.34 ms. The paired difference ranged from an 81.07 ms slowdown to a 59.45 ms improvement at 95% confidence. Cumulative CPU increased by a paired 19.5 ticks with an interval spanning zero. No conclusion on tail latency, edit latency, peak memory or other platforms. The native change does not demonstrate cross-image code sharing.

## Reproduction

Use the [Linux prerequisites](baseline.md). At the SDK root run `make -C zx-runtime` and `sh tests/benchmarks/applications/shared-module-memory/static_layout.sh` with a native Werkzeug build. To compare loaders in a single executable, apply `static-selector.patch` only during the experiment, rebuild Werkzeug from `linux.tsx` and run the following from this directory with a fresh output path. The shipped source has no selector. Rebuild without the patch and use zero pairs for a correctness smoke run.

```sh
python3 -B static_instances.py results/new-static.jsonl 12
python3 -B static_audit.py results/new-static.jsonl
```

The [complete run](results/static.jsonl) has six pairs per order, no rejected arms, and a fixed host digest. The [early pilot](results/static-pilot.jsonl) stopped after input arrived too early in the next arm. The [interrupted trial](results/static-interrupted.jsonl) stopped on an unstable or swapped sample before the runtime disposal fix. Neither contributes to the summary. The final harness waits for file replacement, retries unstable mapping reads up to twice, and rejects swapped samples. The [final build](results/static-final.jsonl) is a separate smoke check.
