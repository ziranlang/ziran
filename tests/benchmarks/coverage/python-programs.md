# Python coverage program timings

Build the current compiler and runner from the SDK root. Run this suite alone.

```sh
make -s -j1 build/ziran-compile build/ziran-run
node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-programs.json"
```

The runner discovers every `.py` file in `tests/coverage/python/programs`.
It uses the coverage suite's syntax verifier, stdin, CPython observer and
private displays. Every launch has an empty working directory. GUI processes
also get a private home directory. The script checks the Python input capture,
fixture list, runtime and tool hashes at the beginning and end of the run. It
writes a new report only after all programs pass. Choose a new output path
for each run.

For each program the runner starts CPython 3.13 in isolated mode and saves
separate digests of standard output and standard error. The uninstrumented
reference is the oracle. Where applicable the monitored run must match it.
The compiler then produces one ZX image and the runner checks a warmup launch.
Each engine runs four more times, alternating which engine runs first. Every
launch must match both streams. Elapsed milliseconds include process startup,
private display setup for GUI programs, I/O and exit. Building the image,
creating working directories and monitoring are outside the timed interval.
The report records all eight samples and both medians per program.

Use `node tests/benchmarks/coverage/python-programs.ts --check` for five small
checks, including stdin, diagnostic output, monitored calls and reads, and Tk.
This mode leaves no timing report. These measurements compare complete
programs. Use the separate coverage report for API counts, failures, untested
entries and backend results.

## Measured programs

[Raw timings](python-programs.json) cover all 822 programs in the
[measured checkout](https://git.waozi.xyz/ziran/ziran/commit/dfb5c6461340390794db5014a677102cb439ba28).
The run ended at 2026-12-27T10:58:01.533Z on AMD Ryzen 9 9950X 16-Core Processor (linux x64).
All 6,576 timed launches matched both reference streams. CPython 3.13.5 and
the ZX runner each supplied four samples per program. The ZX column measures
saved images with default runner settings. These timings do not measure
compilation, native code generation, browser execution or individual API calls.

Each time column gives the median of the per-program medians in milliseconds.
The ratio column gives the median of the paired ratios. A ratio above one
means ZX took longer. The win counts compare the two medians for each program.

| Programs | Count | CPython ms | ZX ms | ZX / CPython | CPython faster | ZX faster | Ties |
|---|---:|---:|---:|---:|---:|---:|---:|
| All | 822 | 10.747 | 11.438 | 1.056 | 451 | 371 | 0 |
| Non-GUI | 784 | 10.428 | 10.933 | 1.081 | 445 | 339 | 0 |
| Tk | 38 | 82.440 | 77.897 | 0.942 | 6 | 32 | 0 |

The run verified 2,874 input hashes before and after measurement.
The reference and image digests, output digests and eight elapsed times for
each program are in the JSON. The checkout included coordinated changes to
shared files. Use the recorded fingerprint to identify the measured inputs.
The provider hashes were also checked against the focused coverage capture.

| File | SHA-256 |
|---|---|
| `zx-html.so` | `e4aa65ecb55dc4fef3b4018774f8c708f6899f5d667407ce35b437142528a512` |
| `zx-http.so` | `0783dec1c45de42906af696a1e8618653baa8fcc821426d7981c4a7141eed828` |
| `zx-modules.so` | `7084efef14bd40cf7b1aace7c5837774ceecfc70072497efc2c015d39a5ee340` |
| `python-programs.json` | `76053913f97658d02718789188e9a677a6190086e7de40e7f95e049564ddf27b` |
