# Platform runner measurements

Keep actual raw samples here. A build, parser test or host-only check is not an
application performance result. Do not describe an unmeasured build as optimal.

The Linux baselines retain exact image, runner, provider and AOT hashes in
[Diary](diary-linux.json) and [Printer](printer-linux.json). Each has five fresh
processes under private Xvfb/software GL with concurrent host load. Median
startup / first native render-present wall costs are 559.648073 / 217.675410 ms
for Diary and 906.417898 / 425.497368 ms for Printer. Printer's current image
uses the direct distribution required by Android; its previous Linux-only image
and samples remain in `prior_attempts`. These are instrumented
baselines, with one initial frame per process; they establish no optimality.
[Diary editing](diary-linux-edit-reopen.json) records autosave and second-process
reopen/append, including the earlier ABI failure.
[Printer editing](printer-linux-functional.json) records blank-sheet and actual
local editing/export checks against the same image.

[Clock's five-process baseline](clock-linux.json) retains startup and native
frame samples with medians of 375.175044 / 174.253970 ms for startup / first
render-present wall time. Its earlier [single-run timing](clock-linux-functional.json)
and [editing check](clock-linux-edit-reopen.json) remain separate records,
including Start/Lap/Stop, saving and second-process reopening. All timing
batches retain slow samples and ran under concurrent host load. [Android build identities](android-builds.json)
verify the saved images inside signed ARMv7/ARM64 development APKs; build
verification does not establish installation, startup or device behavior.

[Clock Android](clock-android.json) and [Printer Android](printer-android.json)
retain five successful fresh-process launches on Moto e6 play ZE2223BQZT,
Android 9 / ARMv7, using exactly the Linux image digests. Android median
Activity `TotalTime` / first native render-present wall costs are 404 /
13.039615 ms for Clock and 1408 / 40.153693 ms for Printer. Android Activity
`TotalTime` and Linux process-to-first-completed-present startup cover different
intervals; these values do not establish a cross-platform speed ratio. Native
frame samples are instrumented wall costs, not app CPU or scanout time.
[Clock interaction](clock-android-functional.json) verifies Start/Lap/Stop and
automatic save with fresh-process reopening. [Printer interaction](printer-android-functional.json)
verifies the initial blank sheet, actual native text entry and live preview;
Android export and save/reopen remain untested. Screenshot hashes and raw OCR
are retained; the original binary screenshots stay in each app's normal build
outputs. The dedicated development packages remain installed and were stopped
before releasing the Moto. These APKs predate the opt-in input latency producer.

[Diary Android](diary-android.json) retains an installation failure, with no
launch or frame samples. Its dedicated test package conflicts with the existing
`xyz.waozi.diary` application's canonical installed-service provider. The real
app, drafts and exported service contract were preserved. A differently named
package alone cannot coinstall the same canonical application identity. Diary
is verified through an in-place update of the canonical app instead, recorded
below; changing or removing its provider is not an acceptable substitute. ARM64 libraries were
built and inspected, but this Moto run executes ARMv7 only. No Pixel run or
optimality claim is established by these results.

`headless.json` records the most recent headless gate, including build failures.
Run it as described in [the headless check](../../headless/README.md).
`headless-build-host.json` records the separate SSH-host proof, including failed
host prerequisites. Its current failure means display-free execution remains
unverified; historical desktop dependency checks do not supersede it.
The replacement link/runtime audit is `tests/headless/trace.py`, which retains
`headless-trace.json` with parsed glibc loader evidence in the granted slot.
Temporary loader logs are deleted after hashing and auditing.
It is prepared, not yet verified; see the headless README for prerequisites.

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
  --image ../waozi/printing/build/printing.zx \
  --apk ../waozi/printing/build/printing.apk \
  --output tests/benchmarks/platform-runners/printer-android.json
```

Build the development APK with `ZIRAN_ANDROID_FRAME_TIMING=1` and
`ZIRAN_ANDROID_STARTUP_TIMING=1` and explicit `ZIRAN_ANDROID_EXECUTION=aot`.
Functional device checks use bundled runner execution instead; see
[Android execution modes](../../../android/performance.md).
The collector verifies both the image inside
the APK and the installed APK's digest. It retains raw `am start -W`, native
startup phases, `ZX_FRAME` logcat and `gfxinfo framestats` output for each launch. Native frame cost is render-thread wall time through
EGL present submission. It excludes app/layout work, render queue wait and
scanout. The separate UI-thread intended-vsync-to-completion samples do not
measure the SurfaceView renderer. Zero valid native frame samples, failed
launches and failed installs fail the run. These idle startup
windows do not establish editing correctness, interaction latency, sustained
frame performance or which compiled app/module bodies were entered. Verify
those separately before drawing optimization conclusions.

`linux.py` verifies the image in a native package and runs it on a private Xvfb
display without pointer motion or other startup input. The opt-in
`ZIRAN_FRAME_TIMING=1` provider diagnostic records the render thread's monotonic
start/end stamps after scene dispatch and through native GPU present submission.
This wall time excludes application/layout work, render queue wait and scanout;
Android's native diagnostic brackets the equivalent render/present work;
its separate UI-thread metric measures a different interval. Logging happens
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

[Strict runtime-neutral check](runtime-neutral.json) records 764 existing
language-policy observations, with zero new or resolved observations, against
a freshly built private portable archive. Strict completion fails. The separate
policy ratchet and 19 self-tests pass; that is not runtime conformance. Both npm
commands honor `BUILD_DIR`, so the archive built is the archive inspected.

[Diary's in-place update](diary-canonical-update.json) installs version 11 over
the owner's canonical Diary on the Moto with the signer and data files kept. The
APK and the Linux package contain the same image. Both keep the caret during a
correction in the middle of the text; the phone run also covers the failed-save
toast, Retry and a process restart. Five cold starts took 1271 to 1350 ms
`TotalTime`. The APK has no frame timing producer, so Diary's native frame cost on
Android remains unmeasured. The earlier read-only
[update prerequisites](diary-android-update-prerequisites.json) are retained.
