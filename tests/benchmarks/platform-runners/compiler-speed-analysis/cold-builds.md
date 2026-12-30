# Fresh TSX builds

Run from the SDK root with a built compiler. Pass a project entry in its project root or one or more SDK examples. Use `--direct` for the prebuilt compiler alone. The default includes the checkout launcher. Use the same mode for both captures.

```sh
bench=tests/benchmarks/platform-runners/compiler-speed-analysis
python3 -B "$bench/measure-cold.py" build/before.json examples/react/main.tsx examples/material-gallery/main.tsx --direct
# Rebuild after the compiler change.
python3 -B "$bench/measure-cold.py" build/after.json examples/react/main.tsx examples/material-gallery/main.tsx --direct --baseline build/before.json
```

Each sample launches a new process with a new cache directory and output path. Only locked source package installation and prepared external includes are supplied before timing. The OS page cache remains populated. Wall and CPU measurements include compiling module bodies and writing the ZX image. Native host compilation, dependency installation, inspection and a final diagnostic profile are outside the medians. The last row contains that profile. The harness rejects compiler changes within a capture, entry source changes and byte differences in generated images. Keep dependency sources fixed across captures. A matching result alone cannot rule out host load or CPU frequency changes.

## Initial observations on Ryzen 9 9950X

`cold-samples.json` records timings and image identities for three TSX examples. Each group contains seven fresh CLI builds per example. All three groups produced identical images per example. Other work ran concurrently and unrelated phases moved substantially. Do not infer speedup from those sequential groups.

A separate diagnostic build interleaved ten pairs per example, alternating which path ran first. It toggled the counter propagation experiment within one binary. The direct median for React changed from 69.44 to 67.61 ms, Gallery from 78.45 to 77.72 ms and MUI from 36.62 to 37.37 ms. These small mixed differences do not establish a general TSX gain. The diagnostic switch was removed after the experiment.

## Current Breeze and Practice builds

After rebuilding the compiler, run the following from the SDK root with a new output filename.

```sh
bench=tests/benchmarks/platform-runners/compiler-speed-analysis
python3 -B "$bench/cold-current.py" --check
flock -s build/.compiler-write.lock python3 -B "$bench/cold-current.py" --output "$TMPDIR/current-cold.json"
```

`--check` reads the active app sources, lockfiles, local links, reference includes and compiler identity. The capture alternates which app goes first for eight rounds. Each build uses a fresh process, a private cache and a new output. Dependency installation and image inspection are outside the timer. The receipt records elapsed time, CPU and peak RSS. A ninth build per app samples the compiler process's `/proc` memory counters at 20 ms intervals. Each counter has its own sampled maximum. Those two builds do not contribute to the timing summary.

The runner retains partial results with `valid` set to `false` on failure. It rejects changes in inputs, packages, image bytes or diagnostics. Use a paired experiment with identical sources to attribute a change to a compiler optimization. This single-compiler run measures current absolute times only.

The [December 30 rejected run](cold-20261230.rejected.json) stopped at the input check after installing Breeze dependencies. The app sources changed during the run. No compiler timings or peak memory samples were collected.

### Independent probes

Use `--probe breeze` or `--probe practice` with `--output` to check a single app while other inputs are changing. Each probe runs one timed build and one separate sampled build with fresh caches. Both must pass inspection and agree on image bytes, package contents and diagnostics. A valid probe has no timing summary.

| December 30 probe | Wall ms | CPU ms | Peak RSS KiB | Separate sampled RSS KiB | Image bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Breeze](cold-probe-breeze.json) | 5265.93 | 5029.67 | 610432 | 616168 | 19644532 |
| [Practice](cold-probe-practice.json) | 3026.69 | 2896.98 | 355364 | 356900 | 11897692 |

These observations used different compiler binaries under concurrent load. They establish neither medians nor a speedup. Earlier attempts encountered pre-build drift, compiler replacement and revision changes. The rejected receipts retain the partial measurements for diagnosis only.

## Single-function edits and unchanged builds

From the SDK root with a freshly built `build/ziran-compile`, run

```sh
d=tests/benchmarks/platform-runners/compiler-speed-analysis
python3 -B "$d/measure-edits.py" "$d/local-edits.json" --runs 7
```

Use a new output name for each capture. Each case starts with one warm-up,
changes a single function six times and restores the original on edit seven.
The small C case rewrites a temporary source. React edits the `Cup` color
through the compiler's source overlay so the checkout stays untouched.
For each version the harness measures an isolated cache, a persistent cache
and output path, and an immediate unchanged repeat on that path. It checks
each image with `inspect`, compares both rebuilds against the isolated image,
and verifies that each edit changes the image and the revert restores it.

Times include CLI process launch through exit and image publication. Source
preparation, inspection and hashing are outside the timer. Each invocation
starts a process. The OS page cache stays warm. `edit-baseline.json` records
one local run on a shared machine. Differences between columns alone do not
establish incremental compilation or a speedup.
