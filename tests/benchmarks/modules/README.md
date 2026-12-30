# Module benchmarks

Run `npm run bench:modules` on Linux with Node on `PATH`. Use
`-- --module xterm` or `-- --module marked` for one module and
`-- --output /tmp/modules.json` to save the report with every sample.

Each workload is one C program. The runner builds it as a ZX image and as a
native executable, and bundles [`reference.mjs`](reference.mjs) with the pinned
upstream packages. Every run starts a fresh process.

| Workload | What is timed | Runs |
|---|---|---|
| xterm edit | One character changes on row ten of an 80 × 24 terminal, then the view's rows are evaluated. The full mode calls `refresh(0, 23)` first. | ZX, native |
| xterm output | 18 kB of colored lines with wide characters is written to a terminal without a view. | ZX, native, xterm.js |
| Marked edit | One paragraph changes in a document. The full mode calls `parse`, the incremental mode keeps one `createDocument()`. | ZX, native, Marked (full) |
| Marked parse | A 17 kB document with headings, lists, tables, code and reference links is parsed to HTML. | ZX, native, Marked |

xterm.js draws rows only in a browser, so its edit time is not compared here.

## Sampling

The ZX clock counts whole milliseconds. After three warm-up steps, each of 20
samples repeats its step until 40 ms have passed and reports the time per step.
An edit sample ends on an odd count, so successive samples leave alternating
states. The median and nearest-rank p95 of the 20 samples describe latency.
Edits per second is the reciprocal of the mean. Throughput is the input size
divided by the median. Build time and compiler memory are excluded.

Peak memory is the resident high-water mark of the whole process: image
loading, warm-up, output and, for the upstream libraries, the Node runtime.
Linux carries the high-water mark of a forking process into its child, so the
small [`peak.c`](peak.c) launcher starts each workload and reads it with
`wait4`. An empty program reports about 1.4 MiB this way.

Edit samples include the bookkeeping that counts reused rows or blocks. The
harness counts terminal rows with identical node references between frames.
Marked's `stats()` counts reused top-level blocks, including whitespace tokens.

## Checks

A run fails unless all of these hold:

- Full and incremental edits serialize to the same view tree or HTML on every
  sample, in both runtimes, and alternate between two distinct results.
- Marked's own `parse` returns the same HTML for those edits.
- The incremental mode reuses rows or blocks. The terminal's full mode reuses none.
- The final terminal screen, cursor and buffer length, and the parsed HTML,
  match between ZX, native and the upstream library.

## Measuring on another machine

`-- --prepare DIRECTORY` builds the images, executables, image runner, launcher,
reference bundle and a manifest of their SHA-256 digests, without timing anything. Copy
the directory to the measuring host and run
`python3 DIRECTORY/run.py --measure DIRECTORY --output report.json` there. That
host needs Python 3 and Node, not this checkout. The measurement refuses inputs
whose digests changed. Compare runs from one host. Timings vary with load and
are separate from API coverage percentages.

Publish a complete report as `website/site/assets/module-performance.json` and render
the coverage pages again.
