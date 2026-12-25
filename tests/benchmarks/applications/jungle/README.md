# Jungle Academy on Linux

From Ziran with the sibling `../waozi/jungle` checkout and its assets available,
run the following with Python 3.11+, Pillow with XCB, Xvfb, xdotool and
tesseract with the eng language.

```sh
tests/benchmarks/applications/run --app jungle --platform linux --output /tmp/jungle.json
```

Omitting `--output` replaces [linux.json](linux.json). Update its SHA-256 and
measurement time in `../../suites/run-status.json` when publishing a run.
`--runs N` sets the number of fresh profiles per mode. `--zx01` or `--zx01-aot`
select a single mode. By default the starting mode alternates between pairs.
The two measured participants are execution modes of one compiler build: the
same packaged ZX01 image run by the reference interpreter and by its matching
native AOT library. This suite compares those two modes on identical scenes; it
does not compare compiler releases.

The checkout compiler packages `app.tsx` once. The Linux host runs that ZX01
image in the requested mode. Each process's memory map must agree with the
requested mode. Assets are read from Jungle. Artifact sizes cover the image,
generated code, host, launch configuration and providers. The report
fingerprints tracked edits outside the benchmark directory in both working
trees. Local untracked inputs are outside that fingerprint.

Each run starts in the book chooser, opens the Picture books shelf, switches
the Animals and Landscapes filters, opens the Wild animals reader, turns one
page forward and back, returns, opens the Stories shelf, exercises the Fairy
tales and Chapters filters, opens a fairy tale, turns one page forward and
back, opens the Mowgli chapter grid, wheel-scrolls it, reflows to the 412 × 850
portrait size and wheel-scrolls again. The current bookshelf mode keeps the
other activities disabled. The runner checks both saved reading positions in
the fresh profile. The 20 checkpoints compare mean RGB in four equal columns
from 20% to 50% of the window height against [regions.json](regions.json),
recorded from visually reviewed screens. Each channel may differ by up to 8.
These checks detect wrong paintings and screens. Review typography separately.

The report records five metrics. Launch-to-library is the startup time. The
first shelf tap to its illustrated response is the first interaction. The two
chapter-grid wheel-scroll steps (four clicks at 1280 × 720, two at 412 × 850)
are summed as the scrolling measurement. Total interaction latency sums the 19
input-to-image intervals, and peak memory is the largest VmHWM observed at any
checkpoint. All timings include dispatch, polling and readback on a private
Xvfb display, and measure visible transitions, with no per-frame or hardware
GPU claims. Wheel input is used because the shelves do not pan on a dragged
mouse pointer; a touch device swipes the same scenes instead. The Picture
dictionaries screen is measured outside the timed walk, so the five metrics
and linux.json stay untouched. [captions.py](captions.py) packages the app
with the checkout compiler, runs only the native AOT participant on a private
display with an isolated profile, opens the shelf from the chooser and reads
the second row of English card titles — the titles the renderer corrupted —
with tesseract. Each stage captures every card `rounds` times
([captions-en.json](captions-en.json) holds the expected titles), once at
arrival and once after a genuine reopen of a dictionary, and the run fails
unless every capture reads the expected English words and every capture in a
stage reads identically:

```sh
tests/benchmarks/applications/jungle/captions.py
```

Omitting `--json` writes [captions-linux.json](captions-linux.json); update
its SHA-256 and measurement time in `../../suites/run-status.json` when
publishing a run. There is no stock React Native reference in this report.

# Jungle Academy on the Moto

[android.py](android.py) measures the same scenes on the attached Moto e6 play
(Android 9, armeabi-v7a) through the isolated test identity
`xyz.waozi.jungle.test`, built from the Jungle checkout with `android/build.sh`
and uninstalled after measurement; hold the shared phone lock while it runs:

```sh
flock -w 900 ~/.cache/harmony/moto.lock python3 -B \
  tests/benchmarks/applications/jungle/android.py
```

The Android package has one execution mode — the portable ZX image compiled to
native AOT code for the device ABI — so the report has no interpreter
participant and keeps `comparisonComputed: false`. Startup is the `am start
-S -W` TotalTime of six launches with the first dropped. Three sessions replay
the matched scenes (book chooser, Picture books shelf, Wild animals reader with
narration paused and one page turn forward and back, Stories, the Mowgli
chapter grid and one swipe scroll) and the response to every input is the
first frame the app commits after it, read from `dumpsys SurfaceFlinger
--latency`. Commit timestamps use the device's CLOCK_MONOTONIC, which adb
cannot read directly on Android 9 and which diverges from `/proc/uptime` by
the phone's accumulated suspend time, so each session anchors the clock with
its own launch: `am start -W` returns when the first frame is drawn and the
first commit row of the freshly created surface is that frame. Latencies
include adb input injection and measure frame production, not display
presentation. Every step of session 1 is captured as a screenshot and the
scenes must match the walk; the run is failed otherwise.
