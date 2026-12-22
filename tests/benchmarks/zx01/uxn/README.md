# Equivalent Uxn and ZX01 programs

Both programs start with `x = 1`, `sum = 0`. For each index `i` from zero
through 59,999 they perform these operations, reducing to 16 bits after each
assignment:

```text
x = x XOR (x << 7)
x = x XOR (x >> 9)
x = x XOR (x << 8)
sum = sum + x + i
```

Both write lowercase, four-digit hexadecimal `x`, then `sum`, then LF, and
exit successfully. Expected output is `6a3c1477\n`. The zero-round startup
variant writes `00010000\n`. A separate Python implementation checks native
C, the production ZX runtime and the actual Uxn CLI before timing. The C
frontend uses unsigned arithmetic with explicit masks; the Uxntal program
uses the corresponding short operations. This is one scalar arithmetic
workload, not a general application or instruction-set performance ranking.

The primary [Uxn repository](https://git.sr.ht/~rabbits/uxn/tree/e2ba3392804262c14bab8172f994be23ce2f96aa)
retains the C assembler under `archive/uxnasm.c` and links the separate
[official CLI](https://git.sr.ht/~rabbits/uxncli/tree/8cfc77a7f9d1bfbb2ed74354a5412c9b7f0e21eb).
The harness pins these commits and both complete source-archive SHA-256
digests in `DEPENDENCIES`. It compiles the unmodified source files with
`cc -std=c99 -D_POSIX_C_SOURCE=200809L -DNDEBUG -Os -g0 -s`. Source archives
are read in memory; extracted C files exist only in temporary storage and
are removed after compilation. The tools are installed for the current account
as `~/bin/uxnasm` and `~/bin/uxncli`; the MIT license notices and provenance
manifest are in `~/.local/share/doc/uxn/`. ROMs and reports stay in `build/`.
The [author's opcode reference](https://wiki.xxiivv.com/site/uxntal_reference.html)
defines short arithmetic and shift behavior.

From the SDK root, build the current production host/compiler first, then:

```sh
python3 -B tests/benchmarks/zx01/uxn/run.py --prepare-tools
```

That command installs the pinned official tools and validates both programs
in both hosts. Later invocations verify binary hashes against the manifest.
Missing or changed tools fail; no other VM or binary is selected.

After integration, reserve a quiet allowed CPU with the coordinator and run
one timed suite at a time (`CPU` is that reserved CPU):

```sh
python3 -B tests/benchmarks/zx01/uxn/run.py --cpu "$CPU" --pairs 32 \
  --output tests/benchmarks/suites/zx01-uxn.json
python3 -B tests/benchmarks/zx01/load/current.py --build
python3 -B tests/benchmarks/zx01/load/current.py --cpu "$CPU" --pairs 32 \
  --output tests/benchmarks/suites/zx01-current-load.json
```

The Uxn suite records file bytes and deterministic gzip level 9 bytes for
each ROM/image separately from runtime executable bytes. Runtime executable
sizes exclude shared libraries and SDK tooling. `resource.c` starts a fresh
host for each sample; `CLOCK_MONOTONIC` spans fork/exec through process exit,
and `wait4` supplies child CPU time and Linux peak RSS. The measurement
launcher and Python driver are excluded from runtime disk size and RSS.
Startup is the complete zero-round program, including loading, output and
shutdown. Workload launch-to-exit includes those same phases. The median
paired difference estimates incremental execution cost; it is not an
instrumented execution-only interval. CPU time has microsecond resolution.
No global page-cache flush is performed. Binary/library and input pages may
be warm after validation. Host order alternates across pairs. Every timed
sample validates output and successful exit again.

The current load suite uses the SDK's real loading APIs in `load/probe.c`.
It measures the four published applications plus the two matched ZX images,
with eager and resident loading, warm and cold input-file pages verified by
`mincore`. Each sample gets a fresh process. It records loader time separately
from execution time (including host preparation and stdout flush), and
`VmHWM` before disposal. Published application images are loaded only; the
matched programs also execute and must produce their expected output.
The probe executable footprint is recorded separately from image bytes.

The final [Uxn record](../../suites/zx01-uxn.json) and
[current-loader record](../../suites/zx01-current-load.json) contain 32 pairs
on CPU 0, measured sequentially in a coordinated quiet window on
2026-12-20, SDK `da3f243a2`. Every sample rechecked output and exit status.
Input/runtime SHA-256 checks passed after timing. The records retain raw samples,
source hashes, pinned official Uxn provenance and complete footprints.

| Program | ZX01 launch-to-exit, ms | Uxn launch-to-exit, ms | ZX01 peak KiB | Uxn peak KiB |
| --- | ---: | ---: | ---: | ---: |
| Startup | 0.489 | 0.290 | 2,542 | 1,364 |
| Workload | 4.183 | 3.161 | 2,496 | 1,358 |

The median paired workload-minus-startup difference is
3.682 ms for ZX01 and
2.855 ms for Uxn. It estimates
incremental execution cost; it is not an instrumented execution interval.
Uxn is smaller and faster in this particular scalar 16-bit workload.

| File | ZX01 bytes | ZX01 gzip -9 | Uxn bytes | Uxn gzip -9 |
| --- | ---: | ---: | ---: | ---: |
| Startup program | 4,400 | 2,347 | 161 | 144 |
| Workload program | 4,408 | 2,353 | 163 | 146 |
| Runtime executable | 934,296 | 427,295 | 35,152 | 13,265 |
