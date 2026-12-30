# Python coverage program timings

Build the current compiler and runner from the SDK root. Run this suite alone.

```sh
make -s -j1 build/ziran-compile build/ziran-run build/zx-html.so build/zx-http.so build/zx-modules.so build/zx-process.so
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

## Python library additions

The [library timings](python-library.json) cover 34 more programs measured
on logical CPU 31 at 2026-12-28T04:11:48.669Z with
[the captured SDK](https://git.waozi.xyz/ziran/ziran/commit/04ce1712b3178216370f8ce45d7a05a77db603ce).
All 272 timed launches matched CPython 3.13.5 on both output streams.
Each row shows the median of four launches in milliseconds. Across these
34 programs the median of the CPython values was 11.752 ms and the median
of the ZX values was 39.015 ms. The median paired ZX to CPython ratio was
2.619. Other work on the shared host can affect these timings.

| Program | CPython ms | ZX ms |
|---|---:|---:|
| `codec_surrogates.py` | 6.900 | 11.645 |
| `log_config.py` | 16.370 | 43.841 |
| `log_hierarchy.py` | 14.614 | 37.828 |
| `log_records.py` | 18.197 | 50.387 |
| `long_conversions.py` | 14.427 | 108.032 |
| `loop_base_io.py` | 31.996 | 36.477 |
| `loop_socket_io.py` | 32.916 | 43.893 |
| `loop_socket_ready.py` | 31.684 | 79.957 |
| `mail_headers.py` | 12.712 | 54.708 |
| `mail_transfer.py` | 12.439 | 67.541 |
| `marshal_links.py` | 8.312 | 131.806 |
| `marshal_values.py` | 7.660 | 65.615 |
| `name_suggestions.py` | 7.634 | 124.125 |
| `netrc_files.py` | 9.226 | 24.452 |
| `opts_arguments.py` | 12.619 | 30.454 |
| `opts_callbacks.py` | 12.954 | 37.342 |
| `opts_help.py` | 13.105 | 41.372 |
| `platform_files.py` | 13.444 | 31.153 |
| `pstats_report.py` | 18.357 | 73.217 |
| `regex_unicode.py` | 10.756 | 17.213 |
| `site_printers.py` | 7.052 | 13.047 |
| `socket_receive_into.py` | 10.905 | 19.132 |
| `sre_chars.py` | 6.752 | 8.584 |
| `sre_code.py` | 12.448 | 583.140 |
| `sre_symbols.py` | 11.066 | 26.287 |
| `sre_tree.py` | 12.599 | 49.618 |
| `terminal_colors.py` | 9.776 | 19.450 |
| `timeit_callbacks.py` | 8.572 | 14.957 |
| `ucd_normalize.py` | 7.938 | 64.924 |
| `ucd_props.py` | 8.318 | 25.233 |
| `ucd_stringprep.py` | 8.593 | 40.203 |
| `unittest_logs.py` | 25.168 | 56.371 |
| `zen_import.py` | 8.804 | 11.749 |
| `zlib_strategy_interop.py` | 7.057 | 12.948 |

The four captures cover 956 distinct programs and 7,648 timed launches.
The compiler and provider hashes vary across runs. Each capture retains its
own timings and the supplement records all three earlier report hashes.

`python-library.json` has SHA-256
`1e7d6190fe6fc223b3ce3ecc7764af1e52dcd079e86dd6cbe4c73791d9b30f77`.

For programs added after these 956, include all three supplements in order.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-new.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json
```

## System limits and file transfers

The [three additional programs](python-limits-sendfile.json) ran on logical CPU 31 at
2026-12-28T04:36:03.963Z using [the captured SDK](https://git.waozi.xyz/ziran/ziran/commit/3862f9a0d42fe9a8a50077630f938ec7c120a40a).
The command above includes the three earlier supplements. Both output
streams matched CPython in all 24 timed launches. Each cell gives the
median of four launches including startup.

| Program | CPython ms | ZX ms |
|---|---:|---:|
| `loop_sendfile.py` | 32.858 | 177.638 |
| `os_path_limits.py` | 12.768 | 30.523 |
| `os_system_limits.py` | 7.696 | 29.031 |

The median of the three paired ZX to CPython ratios was 3.772.
The five captures cover 959 distinct programs and 7,672 timed launches.
Each report retains the tool and input hashes for its build.

`python-limits-sendfile.json` has SHA-256
`6c1e865a15c8f8a8908c1737b63d2460a23bf45ac74f64582e04a1803df21847`.

For later additions, append `tests/benchmarks/coverage/python-limits-sendfile.json`
to the command above after `python-library.json`.

## Environment, Unix I/O, process and terminal programs

The [25 additional programs](python-env-unix.json) ran on logical CPU 31 at
2026-12-28T06:40:44.552Z using [this SDK revision](https://git.waozi.xyz/ziran/ziran/commit/2374af752a4589aa48a43993f31e75923af93b5d) with local edits.
All 200 timed launches matched CPython 3.13.5 on both output streams.
Each value is the median of four launches including startup.

| Program | CPython ms | ZX ms |
|---|---:|---:|
| `apple_log_streams.py` | 7.050 | 15.898 |
| `loop_listener_sockets.py` | 30.443 | 40.595 |
| `loop_packet_endpoint.py` | 32.610 | 132.801 |
| `loop_pipe_transports.py` | 31.942 | 83.208 |
| `loop_sendfile_drain.py` | 32.460 | 102.422 |
| `loop_stream_transports.py` | 33.477 | 420.505 |
| `loop_unix_connections.py` | 31.442 | 46.201 |
| `loop_unix_datagrams.py` | 31.627 | 50.134 |
| `loop_unix_readiness.py` | 31.584 | 50.224 |
| `loop_unix_servers.py` | 32.583 | 82.601 |
| `os_configuration_strings.py` | 7.168 | 16.522 |
| `os_env_write.py` | 7.095 | 13.828 |
| `os_fifo_nodes.py` | 6.728 | 12.723 |
| `os_load_average.py` | 6.503 | 10.407 |
| `os_online_cpus.py` | 6.522 | 9.705 |
| `os_process_credentials.py` | 6.617 | 12.595 |
| `os_process_ids.py` | 6.691 | 12.005 |
| `os_process_scheduler.py` | 6.707 | 13.077 |
| `pty_pairs.py` | 7.329 | 21.478 |
| `resource_limits.py` | 6.790 | 15.262 |
| `resource_usage.py` | 6.793 | 17.252 |
| `stream_subclass_hooks.py` | 6.704 | 10.197 |
| `termios_errors.py` | 6.860 | 16.597 |
| `termios_modes.py` | 7.377 | 17.704 |
| `tty_flags.py` | 6.701 | 12.271 |

The median of the 25 paired ZX to CPython ratios was 1.950.
The six reports cover 984 distinct programs and 7,872 timed launches across
several builds. Native and browser comparisons are measured separately.

`python-env-unix.json` has SHA-256
`a9f00f3d07453481974429bd6dfe566da8b24e6146e561dc5c64b24ad3534e75`.

## URL requests, file transfers and responses

[The URL supplement](python-url.json) adds three programs measured on Linux
at SDK `0d2e1ebdd34c` with CPython 3.13.5. The benchmark used the local build
and recorded hashes of the compiler, runner, providers and frozen imports.
Each program matched CPython on both output streams across four timed runs
per engine. The times include process startup.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `url_files.py` | 35.666 | 52.049 |
| `url_requests.py` | 30.303 | 34.477 |
| `url_responses.py` | 12.686 | 15.530 |

The median of the three ZX to CPython ratios was 1.224. The seven reports
cover 987 distinct programs in 7,896 timed launches across multiple builds.
The SHA-256 of `python-url.json` is
`0848e87aa77d756d60e22b3e03463bee489ee2dbb09d2cbfe477dace20655a86`.

Reproduce the URL supplement with the 987 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-url.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json
```

## Filesystem encoding errors

[This supplement](python-filename.json) adds one program at SDK `e7c37d636eb5`.
The program round-trips valid UTF-8 and invalid byte sequences through the
filesystem codec. It also checks argument errors from
`sys.getfilesystemencodeerrors()`.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `sys_filename_codec.py` | 8.455 | 12.849 |

The ZX to CPython ratio was 1.520.
The eight reports cover 988 distinct programs in 7,904 timed launches
across multiple builds. The SHA-256 of `python-filename.json` is
`f7ad86bd2998df62645db00dda49cbb4e7d6f083775df3fd13a4398bfe6901a1`.

Reproduce this supplement with the 988 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-filename.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json
```

## Shared Python module imports

[This supplement](python-imports.json) adds five programs at SDK `cf2db9e88fed`.
The programs exercise module attributes through `encodings`, `ipaddress`,
`uuid`, `xml.parsers.expat` and `xmlrpc.client`. They compare direct imports
with references reached through another module.

All 40 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `encoding_modules.py` | 8.788 | 12.761 |
| `expat_system.py` | 7.902 | 12.201 |
| `ipaddress_functions.py` | 9.508 | 9.898 |
| `rpc_modules.py` | 22.876 | 31.676 |
| `uuid_modules.py` | 11.392 | 19.214 |

The median of the paired ZX to CPython ratios was 1.452.
The nine reports cover 993 distinct programs in 7,944 timed launches
across multiple builds. The SHA-256 of `python-imports.json` is
`ad84f8f035b0dc37ac0eadad3f165e36fd6900e496abe68a0126d09781a42d66`.

Reproduce this supplement with the 993 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-imports.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json
```

## Decimal context limits

[This supplement](python-decimal.json) adds one program at SDK `74313e98696f`.
The program sets the largest precision and exponent range supported by the
64-bit CPython profile. It checks exact `Etiny()` and `Etop()` results,
context copies, arithmetic and rejected out-of-range assignments.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `decimal_limits.py` | 8.171 | 15.556 |

The ZX to CPython ratio was 1.904.
The ten reports cover 994 distinct programs in 7,952 timed launches
across multiple builds. The SHA-256 of `python-decimal.json` is
`74f81a9c7df9be4d9136478daf8a6516991d311f0d4e0ca99d7be6f8a5819d95`.

Reproduce this supplement with the 994 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-decimal.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json
```

## Binary regular expressions and protocol replies

[This supplement](python-protocols.json) adds four programs at SDK `6e5b2eeac316`.
The programs check FTP and IMAP reply parsing without a network connection,
binary regular expressions and signs at the limits of `datetime.timedelta`.

All 32 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `delta_signs.py` | 6.759 | 16.422 |
| `ftp_replies.py` | 14.579 | 20.975 |
| `imap_responses.py` | 17.483 | 32.420 |
| `regex_bytes.py` | 10.147 | 18.830 |

The median of the paired ZX to CPython ratios was 1.855.
The eleven reports cover 998 distinct programs in 7,984 timed launches
across multiple builds. The SHA-256 of `python-protocols.json` is
`faf7102b99bcde053bb501a0e9e7621d64e94bebea448c01f95e08709e83036a`.

Reproduce this supplement with the 998 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-protocols.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json
```

## XML-RPC batches and shared packages

[This supplement](python-multicall.json) adds two programs at SDK `1e22e4f6faa1`.
The two programs exercise queued and repeated XML-RPC calls, individual faults,
malformed results and access to the shared HTTP and URL packages. They run
locally without an HTTP connection.

All 16 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `rpc_multicall.py` | 21.651 | 61.346 |
| `rpc_packages.py` | 21.550 | 43.540 |

The median of the paired ZX to CPython ratios was 2.427.
The twelve reports cover 1,000 distinct programs in 8,000 timed launches
across multiple builds. The SHA-256 of `python-multicall.json` is
`d7814127071dc4c01fb8c8f948b1ae0fe49a672eb25f8939a479c8896a7104b5`.

Reproduce this supplement with the 1,000 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-multicall.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json
```

## Regex assertions and text wrapping

[This supplement](python-lookaround.json) adds two programs at SDK `6f22b44f44f5`.
These programs check nested assertions, fixed-width lookbehind, Unicode
word classes, binary input and the hyphen-aware `TextWrapper` separator.

All 16 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `regex_assertions.py` | 10.005 | 16.406 |
| `textwrap_separator.py` | 10.507 | 26.433 |

The median of the paired ZX to CPython ratios was 2.078.
The thirteen reports cover 1,002 distinct programs in 8,016 timed launches
across multiple builds. The SHA-256 of `python-lookaround.json` is
`ac85340a872952a264d547b07532a8f34d3d5b082a29d7736a22a30194a0e3dd`.

Reproduce this supplement with the 1,002 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-lookaround.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json
```

## XML-RPC proxies and transport operations

[This supplement](python-transport.json) adds five programs at SDK `e7fafe03aff6`.
The five programs exercise connection reuse, request headers, local dispatch,
compression and streamed XML-RPC replies. The separate loopback HTTP test
in `src/compiler/frontends/python/tests/sdk/python_xmlrpc.py` is outside these timings.

All 40 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `rpc_connection.py` | 42.030 | 55.809 |
| `rpc_exchange.py` | 22.641 | 69.943 |
| `rpc_proxy.py` | 22.950 | 72.921 |
| `rpc_response.py` | 22.598 | 80.234 |
| `rpc_transport.py` | 22.460 | 67.542 |

The median of the paired ZX to CPython ratios was 3.089.
The fourteen reports cover 1,007 distinct programs in 8,056 timed launches
across multiple builds. The SHA-256 of `python-transport.json` is
`a0056e93801ad1233cfc08df934179c05a9207fbe87fadac79db12ea0506d892`.

Reproduce this supplement with the 1,007 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-transport.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json
```

## Tar archive headers and listings

[This supplement](python-tarfile.json) adds three programs at SDK `d3e9f21baafd`.
These programs check GNU and PAX extensions, offsets into member data,
listing formats and warnings for the deprecated `TarInfo.tarfile` property.

All 24 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `tar_listing.py` | 13.439 | 32.188 |
| `tar_owner.py` | 14.277 | 32.347 |
| `tar_stream_headers.py` | 13.342 | 48.749 |

The median of the paired ZX to CPython ratios was 2.395.
The fifteen reports cover 1,010 distinct programs in 8,080 timed launches
across multiple builds. The SHA-256 of `python-tarfile.json` is
`939008d14968190a5d84316b9ce496f85ea1466b2b0db7d76d440ab6dddca42b`.

Reproduce this supplement with the 1,010 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-tarfile.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json
```

## File metadata and executable search

[This supplement](python-shutil.json) adds four programs at SDK `778f3ca71df1`.
The programs copy modes, nanosecond timestamps and extended attributes,
check link handling in directory trees and search explicit and inherited paths.
They also compare changes to the text and byte environment mappings.

All 32 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `os_environment_mapping.py` | 10.218 | 32.741 |
| `shutil_metadata.py` | 13.823 | 26.326 |
| `shutil_tree_metadata.py` | 13.152 | 24.594 |
| `shutil_which.py` | 12.783 | 28.875 |

The median of the paired ZX to CPython ratios was 2.082.
The sixteen reports cover 1,014 distinct programs in 8,112 timed launches
across multiple builds. The SHA-256 of `python-shutil.json` is
`26ceac1c45534585709d4395a884e405fdcad6a915dd96be11f1505a3fd7a1c9`.

Reproduce this supplement with the 1,014 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-shutil.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json
```

## Tar extraction, ownership and Linux process controls

[This supplement](python-extraction.json) adds ten programs at SDK `5c305da99115`.
Five tar programs check directory metadata, link resolution, extraction filters,
FIFO creation, device path errors and bounded reads from sparse files. The other
five compare ownership changes, terminal sizes and Linux scheduling operations.
The scheduler tests reapply the current process settings.

All 80 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `os_affinity_update.py` | 6.939 | 12.872 |
| `os_file_owners.py` | 13.313 | 25.722 |
| `os_scheduler_params.py` | 6.888 | 12.323 |
| `os_terminal_dimensions.py` | 7.331 | 16.572 |
| `shutil_owners.py` | 13.618 | 24.087 |
| `tar_extract_links.py` | 15.727 | 39.106 |
| `tar_extract_nodes.py` | 15.048 | 29.537 |
| `tar_extract_policy.py` | 15.651 | 41.431 |
| `tar_extract_tree.py` | 15.624 | 43.498 |
| `tar_member_reader.py` | 13.191 | 32.272 |

The median of the paired ZX to CPython ratios was 2.112.
The seventeen reports cover 1,024 distinct programs in 8,192 timed launches
across multiple builds. The SHA-256 of `python-extraction.json` is
`da8abdb7bee2339b3f86033d5873abd6114036ae42f673e01d986df4a3ab9074`.

Reproduce this supplement with the 1,024 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-extraction.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json
```

## Multiple asyncio listeners

[This supplement](python-listeners.json) adds one program at SDK `05933af94624`.
The server accepts separate requests on two Unix sockets, sends each reply
through the selected listener and releases both descriptors when closed.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `loop_server_group.py` | 32.015 | 53.742 |

The ZX to CPython ratio was 1.679.
The eighteen reports cover 1,025 distinct programs in 8,200 timed launches
across multiple builds. The SHA-256 of `python-listeners.json` is
`3bc3a5a713c7344bc6679adcfca3dd61c326571459316a8fa8d8187f9d2b46a5`.

Reproduce this supplement with the 1,025 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-listeners.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json
```

## Filesystem capacity, process queries and math functions

[This supplement](python-volume.json) adds nine programs at SDK `c3130623b808`.
Three programs check path and descriptor statistics, filesystem errors and
usage in bytes. Three exercise process priorities, CPU times and system
identifiers. Three check the error and gamma functions, fused multiply-add
and sums of products. The priority changes affect only the test process.

All 72 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `math_fused.py` | 6.880 | 12.455 |
| `math_special.py` | 7.297 | 16.639 |
| `math_sumprod.py` | 12.199 | 17.872 |
| `os_priority_changes.py` | 7.258 | 13.171 |
| `os_process_times.py` | 7.280 | 12.080 |
| `os_system_name.py` | 7.171 | 11.281 |
| `volume_edges.py` | 7.689 | 18.680 |
| `volume_stats.py` | 12.538 | 25.513 |
| `volume_usage.py` | 12.856 | 24.493 |

The median of the paired ZX to CPython ratios was 1.815.
The nineteen reports cover 1,034 distinct programs in 8,272 timed launches
across multiple builds. The SHA-256 of `python-volume.json` is
`995ae7a3da5da07869e6ea1684eed79d88157e2a0991e2ce585b7d6b7f375126`.

Reproduce this supplement with the 1,034 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-volume.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json
```

## Integer conversion limits

[This supplement](python-digits.json) adds one program at SDK `109e9259200c`.
The run used compiler `8574d278471b` and host `271dc9a5151f` from the
checkout while SDK pins were being updated. The JSON records the compiler,
runner, provider and frozen import hashes.
The program changes and restores the decimal digit limit. It checks parsing,
formatting, invalid input, power-of-two bases, the minimum limit and a disabled
limit. The conversion tests include Unicode digits and byte strings.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `sys_digit_limit.py` | 8.303 | 40.910 |

The ZX to CPython ratio was 4.927.
The twenty reports cover 1,035 distinct programs in 8,280 timed launches
across multiple builds. The SHA-256 of `python-digits.json` is
`b2d9a3d01f5a6bf79142a1fe837480f2d40e1803b637af298cb5a5b54b54c876`.

Reproduce this supplement with the 1,035 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-digits.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json
```

## Terminal dimensions

[This supplement](python-terminal-size.json) adds one program at SDK `c3fd8d478b36`.
This program compares the terminal size from environment variables and the
original standard output stream. It checks partial dimensions, Unicode digits,
non-terminal output and argument errors.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `shutil_terminal.py` | 12.109 | 24.083 |

The ZX to CPython ratio was 1.989.
The twenty-one reports cover 1,036 distinct programs in 8,288 timed launches
across multiple builds. The SHA-256 of `python-terminal-size.json` is
`f8be47c83856664207e6ba6a55c626c1800329e6c791a2ba66d6ef06e9dc276d`.

Reproduce this supplement with the 1,036 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-terminal-size.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json
```

## Python code objects

[This supplement](python-code-objects.json) adds three programs at SDK `da62db4d2160`.
Three programs compare nested code constants, argument counts, closure names,
byte strings, exception and line tables, source positions and the identity of
code objects attached to methods, generators and frames.

All 24 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `code_fields.py` | 8.058 | 20.702 |
| `code_generator.py` | 6.805 | 7.317 |
| `code_positions.py` | 7.043 | 12.227 |

The median of the paired ZX to CPython ratios was 1.736.
The twenty-two reports cover 1,039 distinct programs in 8,312 timed launches
across multiple builds. The SHA-256 of `python-code-objects.json` is
`40392602d964375370da7003bed0f576042334b0c1b68e431d25df5912320a70`.

Reproduce this supplement with the 1,039 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-code-objects.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json
```

## Generator states and frames

[This supplement](python-generator-state.json) adds two programs at SDK `51b2aee48781`.
These programs check nested delegation, throwing and closing, resuming a
generator from inside itself, and source lines and caller links while a
generator runs and while it is suspended.

All 16 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `generator_frame.py` | 7.426 | 12.684 |
| `generator_state.py` | 7.082 | 8.364 |

The median of the paired ZX to CPython ratios was 1.444.
The twenty-three reports cover 1,041 distinct programs in 8,328 timed launches
across multiple builds. The SHA-256 of `python-generator-state.json` is
`26ae9126ad45307ae9bfc0351171058ddf4046c31595e4deddbd5e3e97725826`.

Reproduce this supplement with the 1,041 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-generator-state.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json
```

## Coroutine creation and origin tracking

[This supplement](python-coroutine-origin.json) adds two programs at SDK `4dfe535ea372`.
These programs check the coroutine type and code object, the creation stack at
several depths, and validation of the origin tracking setting.

All 16 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `coroutine_depth.py` | 6.728 | 6.855 |
| `coroutine_origin.py` | 31.107 | 13.145 |

The median of the paired ZX to CPython ratios was 0.721.
The twenty-four reports cover 1,043 distinct programs in 8,344 timed launches
across multiple builds. The SHA-256 of `python-coroutine-origin.json` is
`7639cd6e65c6494bbb22df9dd9fa51237e72eeb685401bb884da5f3fbcb10d20`.

Reproduce this supplement with the 1,043 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-coroutine-origin.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json
```

## Closure cells

[This supplement](python-closure-cells.json) adds one program at SDK `af95158a7263`.
The program checks shared closure cells, changes through nonlocal bindings,
empty cells, class and comprehension scopes, and descriptor errors.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `closure_cells.py` | 7.416 | 16.294 |

The ZX to CPython ratio was 2.197.
The twenty-five reports cover 1,044 distinct programs in 8,352 timed launches
across multiple builds. The SHA-256 of `python-closure-cells.json` is
`497daf8327fb1706cfd817074b76a5ed269b3932175a636b1d96851242dc7b9c`.

Reproduce this supplement with the 1,044 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-closure-cells.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json
```

## Recursion limits

[This supplement](python-recursion-limit.json) adds one program at SDK `f8c536da6cb0`.
This program compares the exact recursion cutoff, rejected changes,
restoration after errors and the depth of nested generator resumes.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `recursion_limit.py` | 6.987 | 10.370 |

The ZX to CPython ratio was 1.484.
The twenty-six reports cover 1,045 distinct programs in 8,360 timed launches
across multiple builds. The SHA-256 of `python-recursion-limit.json` is
`2b272825e5c9d90173443eca2568bf0c952605f9724d8ea30ed247ce0559e6e3`.

Reproduce this supplement with the 1,045 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-recursion-limit.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json
```

## Coroutine function inspection

[This supplement](python-coroutine-functions.json) adds one program at SDK `28a5535d8e43`.
This program compares coroutine detection for functions, bound methods,
partial applications, generators, library calls and marked wrappers.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `coroutine_functions.py` | 34.187 | 33.600 |

The ZX to CPython ratio was 0.983.
The twenty-seven reports cover 1,046 distinct programs in 8,368 timed launches
across multiple builds. The SHA-256 of `python-coroutine-functions.json` is
`2783d2c402d71fe0f7380083d3564da411c27ece21ed13458cf690000ec781f0`.

Reproduce this supplement with the 1,046 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-coroutine-functions.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json
```

## Interactive helpers and search paths

[This supplement](python-site.json) adds three programs at SDK `236850bfe68b`.
The programs compare exit handling, notices and license pagination,
path normalization and replacement of the interactive helpers.

All 24 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `interactive_exit.py` | 6.753 | 15.304 |
| `site_notices.py` | 6.862 | 17.537 |
| `site_paths.py` | 7.696 | 28.877 |

The median of the paired ZX to CPython ratios was 2.556.
The twenty-eight reports cover 1,049 distinct programs in 8,392 timed launches
across multiple builds. The SHA-256 of `python-site.json` is
`6e29ac3b9f7b20c6396d655522fab4c81a0cb4719b7f916035834e0e98eec1f4`.

Reproduce this supplement with the 1,049 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-site.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json \
  tests/benchmarks/coverage/python-coroutine-functions.json
```

## Python audit hooks

[This supplement](python-audit-hooks.json) adds two programs at SDK `8026fb5b125b`.
These programs check registration order, vetoes, nested events, argument
identity, frame lookup and input with missing or blocked streams.

All 16 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `sys_audit.py` | 7.051 | 8.631 |
| `sys_audit_input.py` | 6.725 | 11.459 |

The median of the paired ZX to CPython ratios was 1.464.
The twenty-nine reports cover 1,051 distinct programs in 8,408 timed launches
across multiple builds. The SHA-256 of `python-audit-hooks.json` is
`3c53afd240fd5856578f4b19a3bb2c6b32253adcab4a9bf7f2de2765c470be6b`.

Reproduce this supplement with the 1,051 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-audit-hooks.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json \
  tests/benchmarks/coverage/python-coroutine-functions.json \
  tests/benchmarks/coverage/python-site.json
```

## Python startup settings

[This supplement](python-startup.json) adds one program at SDK `120f1a08efb7`.
The program compares the isolated startup tuple, its read-only fields,
CPython build metadata and changes to the bytecode cache settings.

All 8 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `sys_startup.py` | 7.495 | 6.737 |

The ZX to CPython ratio was 0.899.
The thirty reports cover 1,052 distinct programs in 8,416 timed launches
across multiple builds. The SHA-256 of `python-startup.json` is
`e35404a4d8f5cdcf208ac56f2cd9a96d18473ea74d44918ff4ba19b66e203536`.

Reproduce this supplement with the 1,052 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-startup.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json \
  tests/benchmarks/coverage/python-coroutine-functions.json \
  tests/benchmarks/coverage/python-site.json \
  tests/benchmarks/coverage/python-audit-hooks.json
```

## Streaming XML with SAX

[This supplement](python-sax.json) adds three programs at SDK `89d9798aab33`.
The three programs compare element, namespace and lexical callbacks,
locator positions, UTF-8 byte boundaries, malformed input, stream closure and
XML generation.

All 24 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `xml_sax.py` | 27.579 | 40.616 |
| `xml_sax_handlers.py` | 30.332 | 43.527 |
| `xml_sax_stream.py` | 29.475 | 59.697 |

The median of the paired ZX to CPython ratios was 1.473.
The thirty-one reports cover 1,055 distinct programs in 8,440 timed launches
across multiple builds. The SHA-256 of `python-sax.json` is
`43ca47acf9d87ffedabf3d4438df8ae6b4b6f2e327e0a8d98b94833c007ecc0c`.

Reproduce this supplement with the 1,055 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-sax.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json \
  tests/benchmarks/coverage/python-coroutine-functions.json \
  tests/benchmarks/coverage/python-site.json \
  tests/benchmarks/coverage/python-audit-hooks.json \
  tests/benchmarks/coverage/python-startup.json
```

## Package discovery and file iteration

[This supplement](python-pkgutil.json) adds five programs at SDK `093b5bb52af2`.
The programs compare ZIP resources and source lookup, cache invalidation,
package walks and namespace paths, dotted and colon names, and iteration
over binary and text files.

All 40 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `file_iteration.py` | 10.801 | 15.893 |
| `pkgutil_names.py` | 17.117 | 50.965 |
| `pkgutil_paths.py` | 30.397 | 58.621 |
| `pkgutil_walk.py` | 35.802 | 60.473 |
| `zipimport_sources.py` | 55.689 | 83.450 |

The median of the paired ZX to CPython ratios was 1.689.
The thirty-two reports cover 1,060 distinct programs in 8,480 timed launches
across multiple builds. The SHA-256 of `python-pkgutil.json` is
`8b28c90867d97536b304e86114613eb5097be5afcdda954a5375d13aac175084`.

Reproduce this supplement with the 1,060 programs at the measured revision.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-pkgutil.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json \
  tests/benchmarks/coverage/python-coroutine-functions.json \
  tests/benchmarks/coverage/python-site.json \
  tests/benchmarks/coverage/python-audit-hooks.json \
  tests/benchmarks/coverage/python-startup.json \
  tests/benchmarks/coverage/python-sax.json
```

## Local socket servers, mail clients and bytearray slices

[This supplement](python-mail-server.json) adds thirteen programs at SDK `f1dac3585c22`.
They compare bytearray slice assignment, inherited stream methods, socket file
lifetimes, POP3, SMTP and LMTP exchanges, address parsing and synchronous
Unix stream and datagram servers. The mail clients use connected socket pairs.

All 104 timed launches matched both CPython 3.13.5 output streams. Each
median includes process startup and uses four samples on Linux.

| Program | CPython median (ms) | ZX interpreter median (ms) |
|---|---:|---:|
| `bytearray_assignment.py` | 9.392 | 8.010 |
| `pop3_errors.py` | 19.604 | 49.371 |
| `pop3_session.py` | 18.933 | 37.585 |
| `smtp_addresses.py` | 26.278 | 77.448 |
| `smtp_connect.py` | 28.697 | 51.136 |
| `smtp_errors.py` | 36.646 | 102.979 |
| `smtp_session.py` | 27.306 | 60.265 |
| `socket_streams.py` | 12.791 | 31.912 |
| `socketserver_datagram.py` | 15.609 | 56.091 |
| `socketserver_errors.py` | 16.235 | 55.409 |
| `socketserver_lifecycle.py` | 14.799 | 52.151 |
| `socketserver_stream.py` | 14.952 | 64.196 |
| `stream_raw_dispatch.py` | 8.673 | 12.957 |

The median of the paired ZX to CPython ratios was 2.518.
The thirty-three reports cover 1,073 distinct programs in 8,584 timed launches
across multiple builds. The SHA-256 of `python-mail-server.json` is
`186ce54b6c4ea868f45c8d6c7b76dd03058467edfd475ef01145026daa176831`.

The measurement used the 1,073 programs at that revision. Seven other inputs
had local differences from the SDK pins, including `package.json`,
`modules/bytes/utf8.h`, `modules/numpy/numpy_linalg.d.ts`, `frames.d.ts` and
`system.d.ts` in `modules/python`, and `locale_methods.h` and `locales.h` in
`src/compiler/frontends/java`. The timing and cross-target runs matched on
all 3,399 input hashes, the compiler, the runner and four service providers.

To repeat the comparison, use the measured program set and run this command.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-mail-server.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json \
  tests/benchmarks/coverage/python-coroutine-functions.json \
  tests/benchmarks/coverage/python-site.json \
  tests/benchmarks/coverage/python-audit-hooks.json \
  tests/benchmarks/coverage/python-startup.json \
  tests/benchmarks/coverage/python-sax.json \
  tests/benchmarks/coverage/python-pkgutil.json
```

For subsequent programs, include all thirty-two previous supplements in order.

```sh
taskset -c 31 node tests/benchmarks/coverage/python-programs.ts "$TMPDIR/python-next.json" \
  --additional tests/benchmarks/coverage/python-additional.json \
  tests/benchmarks/coverage/python-typing-io.json \
  tests/benchmarks/coverage/python-library.json \
  tests/benchmarks/coverage/python-limits-sendfile.json \
  tests/benchmarks/coverage/python-env-unix.json \
  tests/benchmarks/coverage/python-url.json \
  tests/benchmarks/coverage/python-filename.json \
  tests/benchmarks/coverage/python-imports.json \
  tests/benchmarks/coverage/python-decimal.json \
  tests/benchmarks/coverage/python-protocols.json \
  tests/benchmarks/coverage/python-multicall.json \
  tests/benchmarks/coverage/python-lookaround.json \
  tests/benchmarks/coverage/python-transport.json \
  tests/benchmarks/coverage/python-tarfile.json \
  tests/benchmarks/coverage/python-shutil.json \
  tests/benchmarks/coverage/python-extraction.json \
  tests/benchmarks/coverage/python-listeners.json \
  tests/benchmarks/coverage/python-volume.json \
  tests/benchmarks/coverage/python-digits.json \
  tests/benchmarks/coverage/python-terminal-size.json \
  tests/benchmarks/coverage/python-code-objects.json \
  tests/benchmarks/coverage/python-generator-state.json \
  tests/benchmarks/coverage/python-coroutine-origin.json \
  tests/benchmarks/coverage/python-closure-cells.json \
  tests/benchmarks/coverage/python-recursion-limit.json \
  tests/benchmarks/coverage/python-coroutine-functions.json \
  tests/benchmarks/coverage/python-site.json \
  tests/benchmarks/coverage/python-audit-hooks.json \
  tests/benchmarks/coverage/python-startup.json \
  tests/benchmarks/coverage/python-sax.json \
  tests/benchmarks/coverage/python-pkgutil.json \
  tests/benchmarks/coverage/python-mail-server.json
```
