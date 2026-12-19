# Jungle Academy on Linux

From Ziran with the sibling `../waozi/jungle` checkout and its assets available,
run the following with Python 3.11+, Pillow with XCB, Xvfb and xdotool.

```sh
tests/benchmarks/applications/run --app jungle --platform linux --output /tmp/jungle.json
```

Omitting `--output` replaces [linux.json](linux.json). Update its SHA-256 and
measurement time in `../../suites/run-status.json` when publishing a run.
`--runs N` sets the number of fresh profiles per mode. `--zx01` or `--zx01-aot`
selects a single mode. By default the starting mode alternates between pairs.

The checkout compiler packages `app.tsx` once. The Linux host runs that ZX01
image with the interpreter or its matching AOT library. Each process's memory
map must agree with the requested mode. Assets are read from Jungle. Artifact
sizes cover the image, generated code, host, launch configuration and providers.
The report fingerprints tracked edits outside the benchmark directory in both
working trees. Local untracked inputs are outside that fingerprint.

Each run opens the library, navigates both landscape levels, turns a picture
page, exercises all story filters, turns a fairy tale page and resizes the
Mowgli chapter grid from 1280 × 720 to 412 × 850. The current bookshelf mode
keeps the other activities disabled. The runner checks both saved positions
in the fresh profile. The 17 checkpoints compare mean RGB in four equal columns
from 20% to 50% of the window height against [regions.json](regions.json),
recorded from visually reviewed screens. Each channel may differ by up to 8.
These checks detect wrong paintings and screens. Review typography separately.

Launch time includes process startup through the first matching library image.
Interaction time sums 16 input-to-image intervals, including dispatch, polling
and readback on a private Xvfb display. Peak memory is Linux VmHWM through the
last checkpoint. The timings measure visible transitions, with no per-frame
or hardware GPU claims. Both modes use the same compiler. There is no stock
React Native reference or cross-version speedup in this report.
