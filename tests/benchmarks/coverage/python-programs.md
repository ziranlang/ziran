# Python coverage program timings

Build the current compiler and runner from the SDK root. Run this suite alone.

```sh
make -s -j1 build/ziran-compile build/ziran-run
node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-programs.json"
```

The runner discovers every `.py` file in `tests/coverage/python/programs`.
It uses the coverage suite's syntax verifier, stdin, CPython observer and
private displays. Every launch has an empty working directory. GUI processes
also get a private home directory. The script verifies the full Python input capture while freezing the compiler,
runner, providers and import files. It verifies those frozen files, the live
Python fixtures, observer, inventory and benchmark tools again at the end.
It writes a new report only after all programs pass. Choose a new output path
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

[Raw timings](python-programs.json) cover all 851 programs in the
[measured checkout](https://git.waozi.xyz/ziran/ziran/commit/7cb44edaac6810befd08b532ef9116ace46f4044).
The run ended at 2026-12-27T13:10:38.041Z on AMD Ryzen 9 9950X 16-Core Processor (linux x64).
All 6,808 timed launches matched both reference streams. CPython 3.13.5 and
the ZX runner each supplied four samples per program. The ZX column measures
saved images with default runner settings. These timings do not measure
compilation, native code generation, browser execution or individual API calls.

Each time column gives the median of the per-program medians in milliseconds.
The ratio column gives the median of the paired ratios. A ratio above one
means ZX took longer. The win counts compare the two medians for each program.

| Programs | Count | CPython ms | ZX ms | ZX / CPython | CPython faster | ZX faster | Ties |
|---|---:|---:|---:|---:|---:|---:|---:|
| All | 851 | 12.802 | 13.220 | 1.031 | 454 | 397 | 0 |
| Non-GUI | 813 | 12.584 | 12.865 | 1.048 | 446 | 367 | 0 |
| Tk | 38 | 84.164 | 82.382 | 0.961 | 8 | 30 | 0 |

The run verified 2,933 input hashes before and after measurement.
The reference and image digests, output digests and eight elapsed times for
each program are in the JSON. The checkout included coordinated changes to
shared files. Use the recorded fingerprint to identify the measured inputs.
The three provider hashes below were verified before and after the run.

| File | SHA-256 |
|---|---|
| `zx-html.so` | `081dd90c12c50ef0679b3161ac7dbc5d1fac1218cd3bc92cc5d2d7b30fb92b33` |
| `zx-http.so` | `dfa1661ca73b47d81604aafbf295a723f8304b43cbb34fe2e5d40e3651d2fb90` |
| `zx-modules.so` | `043c1d8b0e34be75dbf3f04d3acbc2205b35d8ae239d8988d02c15247da9a75d` |
| `python-programs.json` | `000d3647c9e1834a7cb30869f735219de0fb59fb674f57fe9796b2aa6f899997` |
