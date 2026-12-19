# GUI application benchmarks

Per-application performance of real Ziran apps on the Linux native renderer
compared against the same apps built from a fixed baseline toolchain and
against their own web builds in headless Chromium. The suite answers "is the
renderer getting faster" with full applications — layout, text, input and
animation under scripted interaction — instead of synthetic kernels.

## Applications

`apps.json` lists the counter, account forms and Material UI examples
along with the three Waozi apps Diary, Practice and Inner Breeze. Each
entry carries the app's build working directory, its entry source, the
expected native window size (also the web viewport) and the interaction
script to run.

## What is measured

For each app, the current tree (`current`) and a pinned baseline toolchain
(`baseline`, commit d78951a817b7edc2060c60016397f9f3c6de4970 extracted under
`build/gui/baseline`):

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
40 numbered lines before measurement, then scroll up from the end. The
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
heavy run at a time under the shared benchmark lock:

    flock /tmp/zx04-perf.aI5Mzl3l/bench.lock \
      python3 tests/benchmarks/gui/run.py --sessions 8 \
      --variants current,baseline,web --output build/gui/report.json

Quick self-check with one native counter session and two measured web visits

    python3 tests/benchmarks/gui/run.py --check

The suite exits nonzero when any requested build or session failed, so
scripted runs surface partial captures instead of reporting success; the
report JSON always carries the failing steps with their compiler output.

Everything is interleaved so thermal or background drift hits both variants
alike: per app the harness alternates current/baseline session pairs, all
pinned to the shared benchmark CPU (`taskset -c 31`). Each session gets a
private Xvfb display and a throwaway HOME, with the desktop session
variables cleared, so no run touches the real desktop or another session's
state. App logs land in `build/gui/work/logs/`. Project-folder apps (Diary,
Practice, Inner Breeze) build into their own ignored build/ folders, as the
ziran CLI requires; nothing tracked inside an application repository is
written.

Each native session launches a packaged app, not a bare image: the build
step runs `ziran package` for every variant, producing the runner, the
native module providers (`providers/*.so` — mesh, websocket, storage and
friends) and a `launch.json` in `build/gui/work/packages/<app>-<variant>/`.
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
ziran-lang.org/benchmarks, where each app shows current against baseline and
the web build.
