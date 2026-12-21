# Current ZX01 production loading on Linux

The [final record](../../suites/zx01-current-load.json) measures the four
fresh feature-7 app images and the two matched scalar programs through the
real SDK loading APIs in `probe.c`. It retains all 768 fresh-process samples:
32 pairs for each input, eager/resident mode and warm/cold input-file pages.
Every matched program must emit its independently checked expected output.
App images are loaded without executing their UI.

The suite ran on 2026-12-20 in a coordinated quiet window on CPU 0 at SDK
`da3f243a2`. It records exact image/runtime hashes, the probe-source hash
and executable footprint. A final hash check confirmed every image was
unchanged. The probe executable is separate from each portable image;
its bytes exclude shared libraries.

| App | Warm eager load, ms | Warm resident load, ms | Eager peak KiB | Resident peak KiB |
| --- | ---: | ---: | ---: | ---: |
| Explorer | 4.575 | 0.733 | 4,768 | 3,626 |
| Kanban | 19.633 | 5.664 | 14,806 | 10,192 |
| Terminal | 10.279 | 1.808 | 8,168 | 5,048 |
| Workbook | 5.139 | 0.594 | 5,016 | 3,550 |

| App | Cold eager load, ms | Cold resident load, ms | Eager peak KiB | Resident peak KiB |
| --- | ---: | ---: | ---: | ---: |
| Explorer | 5.193 | 1.365 | 4,778 | 3,634 |
| Kanban | 20.419 | 8.245 | 14,814 | 10,172 |
| Terminal | 10.978 | 2.940 | 8,134 | 5,008 |
| Workbook | 5.703 | 1.220 | 4,986 | 3,566 |

Each cell is the median of its 32 samples. Load time starts at file opening
and ends when the selected loading API returns. Resident mode keeps the
mapping; eager mode retains decoded functions. `VmHWM` is sampled before
disposal. Matched programs additionally report execution (including host
preparation and stdout flush) and total time in the raw record.

## Reproduce

Build the current SDK host/compiler first and validate the matched programs
with the [Uxn suite](../uxn/README.md). Reserve a quiet allowed CPU with the
coordinator. Run these commands from the canonical SDK checkout; they use
its normal `build/` and never copy sources or select another runtime.

```sh
python3 -B tests/benchmarks/zx01/uxn/run.py
python3 -B tests/benchmarks/zx01/load/current.py --build
python3 -B tests/benchmarks/zx01/load/current.py --cpu "$CPU" --pairs 32 \
  --output tests/benchmarks/suites/zx01-current-load.json
```

The driver refuses to overwrite an existing measurement. It alternates warm
and cold input-page order and checks conditioning with `mincore`. It does
not flush the global page cache; executable and shared-library pages may
stay warm.
