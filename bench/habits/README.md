# Habits benchmarks

`desktop.py` measures startup and idle memory on Alpha's physical host, using
fresh isolated guest data and a private Xvfb display for every process. It does
not run on other machines or virtual machines. It scrubs the owner's display,
session bus and data paths, warms each executable once and interleaves nine
samples per implementation. Only processes it starts are stopped.

The endpoint is the first **observed nonuniform frame**, including pixel
sampling overhead. It is not a usable-screen or interaction latency measurement.
Memory is process RSS and observed VmHWM one second after that frame; it excludes
the display server and is not an allocation profiler. SDL uses OpenGL through
Mesa software rendering on the private display; the replacement uses X11.
Each metric uses the same symmetric 1.5×IQR exclusion rule and inclusive
interpolated quartiles. Raw samples and excluded indices remain in the report.

## Initial run, 2026-12-07

Host: physical Alpha, Intel i7-8700, x86_64 Linux. Both implementations ran on
this host during the same interleaved session. Original Habits revision:
`546abd2e4f7fa6889cceedcc75d09bed83285d04`, built with its locked renderer.
Replacement executable SHA-256:
`db2460df114ca2063d46061beea7bf597384e32eecb635495ff94b011f1c14ea`.
This identifies the build before the later compact profile button and X11 font
pixel-size correction; it is not a measurement of the current executable.

| Median | Original | Replacement |
| --- | ---: | ---: |
| First observed nonuniform frame | 1,730.68 ms | 88.87 ms |
| Idle process RSS | 368.06 MiB | 38.92 MiB |
| Observed peak process RSS | 368.06 MiB | 40.58 MiB |

Raw report and private settled frames:
`alpha:/home/wao/.local/share/ziran/benchmarks/habits/2026-12-07/startup.json`
and `startup-{0,1}.png`. The harness records executable hashes, byte sizes,
sample order and ambient load. These are local benchmark runs, not CI results.

**Feature parity is false.** Initial screens differ, and the replacement still
needs the complete Entity account/authentication flows and full Habits parity.
These observations do not establish a performance win for an equivalent app.
Full startup-to-ready, interaction, persistence and account-sync comparisons
remain required after parity, using identical prepared datasets and actions.

Run from Alpha with both current executables and their required asset folders:

```sh
python3 desktop.py \
  --program original /path/to/Habits-desktop_entity \
  --program replacement /path/to/habits \
  --samples 9 \
  --output ~/.local/share/ziran/benchmarks/habits/current/startup.json
```

Raw output must remain outside a source checkout. This benchmark is opt-in and
does not run with ordinary builds or checks.

## Column resizing, 2026-12-07

`resize.py` measures XTest pointer input to the first observed divider pixels on
Alpha's physical host, in a private Xvfb display. Both executables use the same
current five-starter Habits UI and Material stylesheet. This compares core
optimizations within the replacement, separately from legacy app parity.
Widths vary from 151 to 300 pixels, with five warm moves and 60 recorded moves
per executable. Each process gets fresh isolated guest data. Pixel capture and
polling overhead are included; these are neither pure rendering CPU times nor
hardware display latency measurements.

| Repeat run | Before optimization | After optimization |
| --- | ---: | ---: |
| Median input to observed divider | 70.39 ms | 23.49 ms |
| p95 after outlier exclusion | 72.08 ms | 23.75 ms |
| Excluded samples of 60 | 4 | 9 |

The median decreased by 66.6% in this run. A preceding run with the same final
binaries in reverse order measured 68.67 ms before and 26.28 ms after. Programs
run sequentially, not interleaved; ambient load and capture overhead affect the
observations. These results do not establish a sustained 60 fps drag rate.
Both reports retain every sample, executable hash and excluded index. Outliers
use symmetric 1.5×IQR bounds with inclusive quartiles; the repeat report uses
nearest-rank p95 of the retained samples.

Before executable SHA-256:
`33eaad59f9dfbe90fddaf202985705b2ec0b47d89298062e38ad835e1b8c471c`.
After executable SHA-256:
`9deff773a84a19c71295c19e11af957dbd73c375919d845010784fe71e2fb0f0`.
Raw reports:
`alpha:/home/wao/.local/share/ziran/benchmarks/habits/2026-12-07/resize-repeat.json`
and `resize-final.json`. The earlier diagnostic `resize.json` predates the final
native code generation optimization.

The native host retains its frame, clips painting to changed bounds, keeps font
IDs stable and caches computed CSS styles. Browser icon canvases skip unchanged
resource/crop/tint combinations. Temporary native pixel comparisons verified
that retained painting matches full painting through resizing, text reflow,
SVG charts, profile/input changes and viewport changes at 96 and 144 DPI, under
AddressSanitizer and UndefinedBehaviorSanitizer. Ordinary width changes did not
invoke the stationary habit-icon painter; unchanged browser icons received zero
canvas drawing calls during a real drag. These assertions supplement the
benchmark's sampled icon-region checksum, which cannot detect every transient
repaint. Native scene construction still evaluates the complete view on updates.

```sh
python3 resize.py \
  --program before /path/to/habits-before \
  --program after /path/to/habits-after \
  --samples 60 \
  --output ~/.local/share/ziran/benchmarks/habits/current/resize.json
```
