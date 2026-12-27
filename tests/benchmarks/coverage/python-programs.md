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

[Raw timings](python-programs.json) cover all 847 programs in the
[measured checkout](https://git.waozi.xyz/ziran/ziran/commit/768a727c884d8e51834db55cb0b349d9e8a897f0).
The run ended at 2026-12-27T11:55:48.092Z on AMD Ryzen 9 9950X 16-Core Processor (linux x64).
All 6,776 timed launches matched both reference streams. CPython 3.13.5 and
the ZX runner each supplied four samples per program. The ZX column measures
saved images with default runner settings. These timings do not measure
compilation, native code generation, browser execution or individual API calls.

Each time column gives the median of the per-program medians in milliseconds.
The ratio column gives the median of the paired ratios. A ratio above one
means ZX took longer. The win counts compare the two medians for each program.

| Programs | Count | CPython ms | ZX ms | ZX / CPython | CPython faster | ZX faster | Ties |
|---|---:|---:|---:|---:|---:|---:|---:|
| All | 847 | 10.686 | 11.550 | 1.072 | 477 | 370 | 0 |
| Non-GUI | 809 | 10.313 | 11.219 | 1.100 | 471 | 338 | 0 |
| Tk | 38 | 81.704 | 77.360 | 0.955 | 6 | 32 | 0 |

The run verified 2,910 input hashes before and after measurement.
The reference and image digests, output digests and eight elapsed times for
each program are in the JSON. The checkout included coordinated changes to
shared files. Use the recorded fingerprint to identify the measured inputs.
The three provider hashes below were verified before and after the run.

| File | SHA-256 |
|---|---|
| `zx-html.so` | `081dd90c12c50ef0679b3161ac7dbc5d1fac1218cd3bc92cc5d2d7b30fb92b33` |
| `zx-http.so` | `dfa1661ca73b47d81604aafbf295a723f8304b43cbb34fe2e5d40e3651d2fb90` |
| `zx-modules.so` | `7a22b61aa08480ffa6583abc677f1bd4409b5243b20b0eca0b9c3be0d69cff6b` |
| `python-programs.json` | `8c277d6d7e49ec1bef2219064ec5f9fd96b6e94d2a9cc07e9103fe79cd7fdc22` |
