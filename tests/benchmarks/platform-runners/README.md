# Platform runner measurements

Keep actual raw samples here. A build, parser test or host-only check is not an
application performance result. Do not describe an unmeasured build as optimal.

`headless.json` records the most recent headless gate, including build failures.
Run it as described in [the headless check](../../headless/README.md).

`android.py` installs a development APK and measures repeated fresh process
launches with warm filesystem caches. Resolve the endpoint and physical serial
with `devices` first. Build one image with `ZIRAN_DISTRIBUTION=direct`, package
that exact `.zx` for Linux, and pass it to `android/build.sh` for Android. Do not
rebuild separate platform images. Use a dedicated development package so timing
does not interrupt another app or require clearing owner data.

Run through `desktop_run`, for example with the resolved Moto endpoint:

```sh
python3 tests/benchmarks/platform-runners/android.py \
  --serial ZE2223BQZT --physical-serial ZE2223BQZT \
  --package org.ziranlang.platform.printer \
  --image ../waozi/printing/build/app.zx \
  --apk ../waozi/printing/build/app-android.apk \
  --output tests/benchmarks/platform-runners/printer-android.json
```

The collector verifies both the image inside the APK and the installed APK's
digest. It retains raw `am start -W` and `gfxinfo framestats` output for each
launch. Frame cost means intended vsync to frame completion, including
scheduling and presentation; it is not native CPU time. Zero valid frame
samples, failed launches and failed installs fail the run. These idle startup
windows do not establish editing correctness, interaction latency, sustained
frame performance or which compiled app/module bodies were entered. Verify
those separately before drawing optimization conclusions.

`linux.py` verifies the image in a native package and runs it on a private Xvfb
display without pointer motion or other startup input. The opt-in
`ZIRAN_FRAME_TIMING=1` provider diagnostic records the render thread's monotonic
start/end stamps after scene dispatch and through native GPU present submission.
This wall time excludes application/layout work, render queue wait and scanout;
it differs from Android's intended-vsync-to-completion cost. Logging happens
after each measured interval. Keep these instrumented costs separate from
uninstrumented product performance.

Linux startup runs use a fresh XDG data/config/cache directory per process,
software GL and warm filesystem caches. They preserve the package's AOT setting.
`--profile` selects a separate diagnostic run with entered app/module body traces;
its timings include profiler overhead and must not replace the timing runs.
`--snapshot` saves the first run's private application window for visual checks.
The collector closes the application through its window protocol, retains raw
process output and fails on missing or failed frame samples.

Bind both target reports to the same image digest, retain failures, and verify
the local editor through actual interaction before marking startup complete.
