# Editing benchmarks

Run `npm run bench:modules` on Linux. Use `-- --module xterm` or
`-- --module marked` for a single workload. `-- --output /tmp/edits.json`
writes the measurements and individual timings as JSON.

The runner builds a C program for each mode and runs its ZX image in a fresh
process. It skips three warm-up edits and records twenty edits using the ZX
millisecond clock. The median and nearest-rank p95 describe latency. Throughput
is the edit count divided by total timed seconds. Peak RSS comes from Linux
`wait4` for the whole runner, including image loading, warm-up, output and
verification data. Build time and compiler memory are excluded.

- **xterm** fills an 80×24 terminal and alternates a character in row ten. The
  timer covers writing and evaluating the view's rows. The full mode requests
  `refresh(0, 23)` before drawing. The incremental mode updates damaged rows.
  The harness counts rows with identical node references between frames.
- **Marked** alternates one paragraph in a document containing a heading,
  links, inline code, Unicode and emphasis. The full mode calls `parse` and
  the incremental mode retains one `createDocument()` instance. The timer
  covers parsing and HTML generation. `stats()` counts reused top-level blocks,
  including whitespace tokens.

Outside the timed section, the harness compares every serialized view tree or
HTML string with its full counterpart. Both modes must alternate between two
distinct results. A mismatch or a run without reuse fails the benchmark.
Compare modes on the same host. Timings vary with load and are separate from
API coverage percentages.
