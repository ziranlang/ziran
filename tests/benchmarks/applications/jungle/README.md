# Jungle Academy on Linux

From Ziran with the sibling `../waozi/jungle` checkout and its assets available,
run the following with Python 3.11+, Pillow with XCB, Xvfb and xdotool.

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
dictionaries screen is outside the walk because some of its per-language card
titles currently render as changing wrong glyphs; no measured screen shows
that corruption. There is no stock React Native reference in this report.
