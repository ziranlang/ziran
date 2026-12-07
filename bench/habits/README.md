# Habits startup baseline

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
