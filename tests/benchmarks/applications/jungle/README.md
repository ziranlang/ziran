# Jungle Academy on Linux

From Ziran with the sibling `../../waozi/jungle` checkout and its assets available,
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

Each run starts at the tiger welcome, taps Open bookshelf, selects Picture books,
switches
the Animals and Landscapes filters, opens the Wild animals reader, turns one
page forward and back, returns, opens the Stories shelf, exercises the Fairy
tales and Chapters filters, opens a fairy tale, turns one page forward and
back, opens the Mowgli chapter grid, wheel-scrolls it, reflows to the 412 × 850
portrait size and wheel-scrolls again. The runner checks both saved reading positions in
the fresh profile. The 21 checkpoints compare mean RGB in four equal columns
from 20% to 50% of the window height against [regions.json](regions.json),
recorded from visually reviewed screens. Each channel may differ by up to 8.
These checks detect wrong paintings and screens. Review typography separately.

The report records five metrics. Launch-to-welcome is the startup time. The
Open bookshelf tap to its illustrated response is the first interaction. The two
chapter-grid wheel-scroll steps (four clicks at 1280 × 720, two at 412 × 850)
are summed as the scrolling measurement. Total interaction latency sums the 20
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

## Linux AOT across revisions

[linux.json](linux.json) uses SDK `4fe070f1`, which pins compiler `f5171b0f`.
[linux-welcome.json](linux-welcome.json) records compiler `3fde6ec2` explicitly.
Use `python3 -B run.py --zx01-aot --runs 3 --json linux-welcome.json` here
to repeat the newer measurement. The app, SDK and local edits also changed,
so the differences cannot be attributed to the compiler alone.

Exclude startup and entry to the chooser because the starting screen changed.
For each AOT run, sum the 19 `ms` values from `pictures` through the final
portrait scroll. The median fell from 1368.56 to 1219.73 ms (10.9%). The
Picture books tap went from 47.42 to 51.20 ms and the two scrolls combined
from 619.04 to 624.78 ms. These are medians of three runs per build.

# Jungle Academy on the Moto

[android.py](android.py) measures the same scenes on the attached Moto e6 play
(Android 9, armeabi-v7a) through the isolated test identity
`xyz.waozi.jungle.test`, built from the Jungle checkout with `android/build.sh`
and uninstalled after measurement; hold the shared phone lock while it runs:

```sh
flock -w 900 ~/.cache/harmony/moto.lock python3 -B \
  tests/benchmarks/applications/jungle/android.py --review-dir "$TMPDIR/jungle-review"
```

The Android package has one execution mode — the portable ZX image compiled to
native AOT code for the device ABI — so the report has no interpreter
participant and keeps `comparisonComputed: false`. Startup is the `am start
-S -W` TotalTime of six launches with the first dropped. Three sessions replay
the matched scenes (welcome, book chooser, Picture books shelf, Wild animals reader with
narration paused and one page turn forward and back, Stories, the Mowgli
chapter grid and one swipe scroll) and the response to every input is the
first frame the app commits after it, read from `dumpsys SurfaceFlinger
--latency`. Commit timestamps use the device's CLOCK_MONOTONIC, which adb
cannot read directly on Android 9 and which diverges from `/proc/uptime` by
the phone's accumulated suspend time, so each session anchors the clock with
its own launch: `am start -W` returns when the first frame is drawn and the
first commit row of the freshly created surface is that frame. Latencies
include adb input injection and measure frame production, not display
presentation. Review the first session screenshots before publishing. The harness
stops if the app loses focus or an input produces no frame.

[android.json](android.json) pins compiler `f5171b0f` through SDK `24306388`.
[android-welcome.json](android-welcome.json) records compiler `3fde6ec2` and
Jungle `bfcb4a4`, before the Picture books spacing change. With the new
`tap-open-bookshelf` excluded, the median sum for the 11 shared events fell
from 13819.5 to 11018.1 ms across three sessions per build. Stories fell
from 1938.9 to 945.7 ms and the chapter grid from 2599.2 to 1267.5 ms.
Picture books rose from 970.2 to 1156.0 ms and returning to that shelf from
974.2 to 1185.0 ms. App and SDK changes, including smaller story previews,
prevent assigning these differences to the compiler alone.

## Shelf input timing on the Moto

[shelf-input.json](shelf-input.json) compares original covers with 384 × 256
previews. Both development builds used the same local Ziran checkout and
`android/build.sh build` with `ZIRAN_ANDROID_ABIS=armeabi-v7a`,
`ZIRAN_ANDROID_PACKAGE=xyz.waozi.jungle.speed.test`,
`ZIRAN_ANDROID_INPUT_TIMING=1` and `ZIRAN_ANDROID_FRAME_TIMING=1`.
The report records the checkout HEADs and hashes of the APKs and embedded
`assets/app.zx` images. This measures an app change with one toolchain.

Install each build fresh under the phone lock. For each of three sessions,
force-stop and launch `com.ziran.app.ZxActivity` with `am start -S -W`.
Wait three seconds after launch and after each `input tap` in portrait.
Tap Stories (360, 986), Chapters (360, 280), then Mowgli (191, 700).
Check foreground ownership before tapping. Verify each destination with a
screenshot in the first session. Uninstall the test app after each build.
The first baseline launch waited for the phone to wake. Launch times are
excluded from all samples.

Each [raw trace](shelf-input/) is named by build and session, in report order.
Collect `ZX_INPUT` lines with `logcat -d --pid=PID -v raw -s ZX_INPUT:I` and
parse each process separately with the [input timing collector](../../platform-runners/input-latency.md).
`total` is the midpoint of the touch-up to first correlated successful EGL
swap bounds, with half the interval given by `boundRadius`. `delivery` uses
Android uptime from the event to receipt. `queue` ends at dispatch start.
Phase medians are independent. These samples exclude host injection before
touch-up and display scanout. They cannot be compared directly to `android.json`.

| Median of three taps per build (ms) | Original | Preview | Dispatch end to submit, original → preview |
| --- | ---: | ---: | ---: |
| Stories | 1045 | 448 | 960 → 366 |
| Chapters filter | 60 | 54 | 3 → 3 |
| Mowgli grid | 1733 | 400 | 1572 → 241 |

Most of the improvement came between dispatch return and GPU submission.
Delivery took 14–17 ms across the six medians. The trace does not isolate
image decoding from other frame preparation in that interval.
