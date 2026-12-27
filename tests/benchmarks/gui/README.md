# GUI application benchmarks

The suite runs the same apps on the Linux native renderer and in headless
Chromium. It measures layout, text, input and animation under scripted
interaction. An optional paired run compares two ZX01 toolchains.

## Applications

`apps.json` lists the counter, account forms and Material UI examples
along with the three Waozi apps Diary, Practice and Inner Breeze. Each
entry carries the app's build working directory, its entry source, the
expected native window size (also the web viewport) and the interaction
script to run.

## What is measured

Each native run measures the following quantities.

- cold start to first frame — launch to the first visible content change;
- frame cadence during the scripted phases (p50/p90/p99 of intervals between
  visible content changes);
- input-to-frame latency for clicks, per-keystroke typing and wheel scrolls;
- CPU time per frame inside the measured phases and peak resident set size;
- packaged image size.

The web leg builds the same app with `--target web` and measures
navigation-to-first-contentful-paint, rAF frame intervals, input-to-frame
latency, browser-tree CPU jiffies per visit and peak RSS. Chromium loads the
local files on a secure origin so apps can use Web Locks. Any page error,
including during warmup, or missing measured visit fails the suite. The
report retains the error and the number of successful visits.

Diary starts with a blank editor in each private profile. Both runners type
40 numbered lines before measurement, then scroll up from the end six times.
Each step sends one 48-pixel X11 wheel detent or the same browser delta.
Larger jumps reach the top before all six inputs have a visible effect. The
browser pairs each input with the first animation frame after it arrives,
including wheel events delivered asynchronously. The Material UI browser
script scrolls to the dialog button, opens the dialog twice and verifies
that Escape and Cancel each close it. Unknown scripts, dropped input events
and missing input-to-frame samples fail the visit.

A "frame" on the native leg means a visible content change: the harness
samples the window's pixels and stamps every hash change. X DAMAGE reports
nothing on this Xvfb (even correct DamageCreate requests are answered with
BadRequest), so damage is only counted as a diagnostic. Pixel sampling is
throttled to about 64 MiB/s per session, which sets the recorded
`frame_poll_ms` granularity per window size. Web-leg "frames" are
requestAnimationFrame callbacks, so its cadence reflects the browser's frame
production rather than a physical display; compare the two legs on cold
start, latency and CPU, and read frame cadence per leg on its own terms.

## Running

From the repository root, through the managed project command service, one
heavy run at a time. Use a free measurement window.

    mkdir -p build/gui
    python3 -B tests/benchmarks/page_inputs.py gui --output build/gui/before.json
    make -j1 build/ziran-ui
    python3 -B tests/benchmarks/gui/run.py --sessions 8 \
      --inputs build/gui/before.json --work build/gui/capture \
      --variants current,web --output build/gui/report.json

Use a fresh output location on each run. With `--inputs`, the runner records
`inputs-built.json` in the work directory. A change to the SDK, apps, linked
modules or harness during packaging stops the run before the first session.
Practice and Breeze both consume Three. Keep linked modules stable until the
runner prints `GUI builds complete, launch inputs hashed`. During measurement
keep the harness and packaged launch inputs stable. SDK source files are no
longer consumed at that point.

Quick self-check with one native counter session and two measured web visits

    python3 tests/benchmarks/gui/run.py --check

The suite exits nonzero when any requested build or session fails. The report
records failing steps and compiler output. A rejected source check stops before
timing and leaves the changed paths in `inputs-built.json`.

For an explicit comparison, select `--variants current,baseline,web` and
pass `--baseline-root` with the path to a clean ZX01 SDK with Git history.
The report records its revision. Each compiler must produce a ZX01 image
before the harness packages it. The default run uses the current SDK alone.

The harness alternates native sessions between paired toolchains and pins
all sessions to the shared benchmark CPU (`taskset -c 31`). Each session gets a
private Xvfb display and a throwaway HOME, with the desktop session
variables cleared, so no run touches the real desktop or another session's
state. By default, temporary builds and logs are removed on exit. Pass
`--work "$new_directory"` to retain them. The directory must be new.
The catalog builds each entry file directly into scratch space. The report
records the launch files in `launch_sha256`. Each packaged image and host
must match the build inputs. Changes to packaged providers, configuration,
images, binaries or measured browser assets during sampling fail the app.

Each native session launches a packaged app, not a bare image: the build
step runs `ziran package` for every variant, producing the runner, the
native module providers (`providers/*.so` — mesh, websocket, storage and
friends) and a `launch.json` in `packages/<app>-<variant>/` inside the run directory.
Sessions then start `ziran-ui --config launch.json`, so apps that call into
module C get exactly the providers a daily `ziran run` would load. The AOT
`program.so` that packaging also emits is removed from the launch
configuration: measured sessions run the interpreter, matching the
execution mode of the other ZX suites and of `ziran run`.

## Files

- `apps.json` — the application catalog;
- `session.py` — one measured session: private display, scripted input,
  frame stamps, CPU/RSS sampling;
- `run.py` — builds, session loop, aggregation, the report JSON;
- `web.mjs` — the Chromium leg, invoked by `run.py` per app.

Results are recorded per commit under `tests/benchmarks/suites/` and published to
ziran-lang.org/benchmarks, where each app shows the available native measurements and
the web build.

## Native scene and event costs

`round-boxes.c` measures CPU time for scene capture alone. Each palette has
11 opaque colors on 33 bordered 28px discs at 2× scale. On a Ryzen 9 9950X
with `cc -O2`, the median of 21 fresh palettes fell from 726 to 5 µs, and
the immediately repeated captures from 9 to 5 µs. `round-boxes.csv` names
the Git blobs of `src/platform/gpu/scene.c`. Real lists may reuse a single
color. This fixture excludes presentation and GPU execution.

`bind-events.c` registers seven handlers on a day button with 16 properties.
It also checks declaration order, colliding names, duplicate keys and a
frame property that changes a later callback. Run from the Ziran root after
building `build/libzx.a`.

```sh
cc -std=gnu11 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -Isrc -Isrc/zx -Izx-runtime/.deps/spec/src tests/benchmarks/gui/bind-events.c \
  src/zx/ui/properties.c src/zx/ui/ahead.c src/zx/ui/tree.c src/ui/css/values.c \
  src/ui/css/numeric.c src/ui/css/syntax.c src/zx/frames.c src/zx/context.c \
  build/libzx.a -lm -o build/bind-events
build/bind-events
```

`bind-events.csv` identifies `src/zx/ui/properties.c` by Git blob. Three
cycles of baseline, candidate, candidate, baseline on logical CPU 0 of the
same desktop yielded 54 samples per version. Median CPU time per 100,000
registrations fell from 51.85 to 43.28 ms. This measures event binding only.
