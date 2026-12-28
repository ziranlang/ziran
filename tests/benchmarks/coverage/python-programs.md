# Python coverage program timings

Build the current compiler and runner from the SDK root. Run this suite alone.

```sh
make -s -j1 build/ziran-compile build/ziran-run
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-programs.json"
```

The runner discovers every `.py` file in `tests/coverage/python/programs`.
It uses the coverage suite's syntax verifier, stdin, CPython observer and
private displays. Every launch has an empty working directory. GUI processes
also get a private home directory. The script verifies the full Python
input capture while freezing the compiler, runner, providers and import files.
It verifies those frozen files, the live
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

[Raw timings](python-programs.json) cover all 918 programs present at
[capture](https://git.waozi.xyz/ziran/ziran/commit/57b30776705de96f4f809ea7a1ac9abb8716a8e8).
The run ended at 2026-12-28T00:58:04.860Z on AMD Ryzen 9 9950X 16-Core Processor (linux x64).
All 7,344 timed launches matched both reference streams. CPython 3.13.5 and
the ZX runner each supplied four samples per program. ZX ran saved images with
default runner settings. Measurements include the 851 programs from the prior
run, with `cast_values.py` expanded, and 67 additional programs.

Both engines ran on logical CPU 31. Other work on the shared host could affect
these wall times. Use an available logical CPU on other machines. Compilation,
native execution, browser execution and individual API calls were not timed.

Each time column gives the median of the per-program medians in milliseconds.
The ratio is the median of paired ZX to CPython ratios. A ratio above one means
ZX took longer. Win counts compare the two medians for each program.

| Programs | Count | CPython ms | ZX ms | ZX / CPython | CPython faster | ZX faster | Ties |
|---|---:|---:|---:|---:|---:|---:|---:|
| All | 918 | 21.378 | 23.330 | 1.080 | 528 | 390 | 0 |
| Non-GUI | 880 | 20.724 | 22.353 | 1.096 | 520 | 360 | 0 |
| Tk | 38 | 89.790 | 83.627 | 0.961 | 8 | 30 | 0 |

The harness checked 3,119 input hashes during setup. The checkout included
uncommitted changes. The JSON fingerprint identifies the measured inputs.
At exit the harness verified the 1,257 frozen imports, the compiler, runner,
three providers, CPython, Node, benchmark scripts and live Python suite inputs.
The JSON records source, image and output hashes for each program.

| File | SHA-256 |
|---|---|
| `ziran-compile` | `c86d42a050bcc6dcfef540429175e8c42c8e6df5eadacd07500d61a6b800ddff` |
| `ziran-run` | `5764b17f40ce9f7afd9be40f656de44a8c97240ccacb05a81eff79138c05dfe5` |
| `zx-html.so` | `948bc066e31a3e4be5f92ca4f2d91207b31169dcc0626551f0c36da11368db8f` |
| `zx-http.so` | `0c28ffae134a49477c8411ff0a857e48561a8b7f115a303bdd877fb825057c7e` |
| `zx-modules.so` | `db3b1e769bb5de8192295216dd9f031309504e061ec77ec608ec6151b30e1ade` |
| `python-programs.json` | `89cc5a98bb134130098c9d1fcaf2d31215a9d1a13a7073366e76960c9e04320b` |

## Additional programs

After building the current compiler and runner, use `--additional` to measure
every program added since `python-programs.json`.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-additional.json" --additional
```

The harness checks the CPython version, sample count and inventory digest.
It rejects duplicate baseline entries, missing or changed baseline sources and
an empty set of additions. The separate report includes the baseline file's
SHA-256 digest. The default command still measures the entire directory.

For later additions, list earlier supplemental files after `--additional` in
capture order. The runner checks their hashes against the recorded history,
verifies each source and recomputes medians from the recorded samples. It
stops before timing if the destination exists or all programs are accounted for.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-next.json" \
  --additional tests/benchmarks/coverage/python-additional.json
```

The [additional timings](python-additional.json) were recorded on CPU 31 at
2026-12-28T01:04:01.920Z with [this SDK checkout](https://git.waozi.xyz/ziran/ziran/commit/c2c3d6dd144467dbea4d8700809cdfc463547589).
The report fingerprints the compiler and uncommitted harness changes used for
this run. All 16 timed launches matched both reference streams. The table gives
the median of four launches per engine in milliseconds.

| Program | CPython ms | ZX ms |
|---|---:|---:|
| `context_classes.py` | 52.523 | 19.281 |
| `tar_materialize.py` | 21.064 | 34.674 |

The two captures cover 920 distinct programs and 7,360 timed launches. They
used different compiler binaries, so the 918-program statistics stay separate.

`python-additional.json` has SHA-256
`2e3b76919e26cb42ef9a24776b2f9efd9e5172619473ab03cc9fd4be9bfce378`.

## Typing streams

The [typing stream timings](python-typing-io.json) used the previous command
on logical CPU 31 at 2026-12-28T01:13:11.915Z with
[the typing stream compiler update](https://git.waozi.xyz/ziran/ziran/commit/ece6201097093db71e915f53fc7393004531598a).
Both programs matched CPython on both output streams in all 16 timed launches.
Each value is the median of four launches in milliseconds.

| Program | CPython ms | ZX ms |
|---|---:|---:|
| `typing_io_methods.py` | 10.836 | 19.431 |
| `typing_io_properties.py` | 9.835 | 16.622 |

All three captures together cover 922 unique programs and 7,376 timed launches.
The third capture used a different compiler and HTML provider. Its report
records the hashes of both earlier reports and all new measurements.

`python-typing-io.json` has SHA-256
`94ff2a9bda7fa090a377e624eac0686361d0731ee8ff590a0683809cbf858e55`.
