# Android frame diagnostics

Functional app tests use `ZIRAN_ANDROID_EXECUTION=runner android/build.sh build
APP.zx`. This packages the app's checked portable image with the native runtime
and selected providers, preserving its package, manifest, version, signing key,
icons and assets. Runtime/provider C objects use the content-addressed cache;
the app does not emit or compile LLVM. Both ABIs and normal optimization remain
enabled. `ZIRAN_ANDROID_RUNNER=1` selects the separate document-viewer application
and must not be used to test an installed app's identity.

The production default is `ZIRAN_ANDROID_EXECUTION=aot`. Use it explicitly for
release builds, near-native performance measurements and the AOT correctness
gate for each compiler landing. Functional device, UI, autofill, PIN and Diary
checks use runner execution; an AOT-specific test must select AOT explicitly.
The packaged-host gate defaults to portable execution:
`python3 tests/android/packaged-image.py --ndk NDK`. Its explicit AOT counterpart
is `python3 tests/android/packaged-image.py --execution aot --ndk NDK`.

Linux functional tests run the same image with `./ziran run APP.zx`, which reuses
the portable CLI or UI host and its providers. Native/AOT application builds
remain separate correctness and performance gates. Execution mode is a build
input, not a fallback after a failed AOT build.

The Android host runs the portable image on `ZxRuntimeThread`. Its Choreographer
callback captures immutable scenes for the independent `zx-gpu` executor, which
presents them to the SurfaceView. The UI thread delivers touch and IME work to
the runtime owner. Structural editor keys use a synchronous call; the waiting
UI thread drains explicit UI commands needed by the runtime. Active background
playback uses a separate timer and the same portable image.

An input handler can publish a complete scene before the next display callback.
`RuntimeFrames` submits that dirty scene before advancing native frame callbacks,
async work, reconciliation or quiet-frame collection. A frame change after that
submission gets another capture, preserving animations and service updates.
Unchanged frame work does not duplicate the input capture. Deferred IME edits
only wake the scheduler; they do not force a capture of an unpublished edit.
Visibility changes and detach cancel pending callbacks as before.

`python3 tests/android/frame-scheduling.py` executes the production scheduler
with deterministic Android/native boundaries. Its input regression first failed
with capture following a simulated 1664 ms native frame. It now verifies capture
before that work at 60/90/120 Hz, both with unchanged work and a later pixel
update. This proves submission ordering, not physical device presentation time.
It cannot bypass a slow input handler, raster capture, GPU work, surface handoff
or a frame that was already executing when input arrived.

`python3 tests/android/presentation-queue.py` extracts the production Android
`draw`, `executor` and `android_gpu_submit` functions and links the real shared
executor. With physical presentation held at a condition gate, new submissions
still return, a newer pending scene replaces the superseded one, and the worker
presents the latest scene with each retired scene released once. This verifies
queue ownership and independence without simulating an EGL latency measurement.

The host exposes these Android trace sections when application tracing is
enabled:

| Section | Work inside the section |
| --- | --- |
| `ZX frame update` | Native frame callbacks, service polling and any resulting scene/layout update, including background playback |
| `ZX scene paint` | Canvas recording for legacy scene-paint entry points |
| `ZX live paint` | Canvas recording for legacy live-image entry points |

The legacy paint sections do not bracket the SurfaceView GPU capture or swap.
Sections use constant names, allocate no per-frame Java objects and close in
`finally` even when native execution throws. Android 10 and later check
`Trace.isEnabled()` first. Earlier supported Android versions use the platform's
trace enablement handling.

For input-to-swap correlation, use a development APK built with
`ZIRAN_ANDROID_INPUT_TIMING=1` and the
[input timing collector](../tests/benchmarks/platform-runners/input-latency.md).
The independent `ZX_INPUT` records carry gesture-up uptime, dispatch boundaries,
publication/capture identity, queue supersession and EGL swap boundaries.
The collector joins IDs, bounds clock conversion and retains incomplete inputs.
This does not measure scanout, Android editor touches or IME delivery. Normal
builds compile out the Java timing branch and native correlation work.

For instrumented native render costs, build the development APK with
`ZIRAN_ANDROID_FRAME_TIMING=1`. The provider logs `ZX_FRAME` monotonic start/end
stamps around surface sizing, rendering and the EGL present call. Logging
occurs after the measured interval and is absent from normal builds. These
wall times exclude app/layout work, queue wait and scanout. Collect only the
dedicated test package's process logs; `gfxinfo` UI-thread frames do not measure
this SurfaceView renderer. Keep instrumented results separate from ordinary
product performance and use platform traces for scheduling/presentation work.

`ZX_UI_WORK` records the phase name and monotonic start and end in nanoseconds.
`tree` and `layout` repeat for measured passes. `submit` is a redraw request.
`capture` covers scene preparation after paint indexing up to GPU submission.
`frame` covers the runtime callback and can enclose tree and layout work.
`data-commit` measures SQLite COMMIT in the app's scalar data store. It
excludes transaction setup, row changes and any rollback. The span contains
only timestamps, with no namespaces, keys, values or paths.
Compare these spans with the corresponding `ZX_INPUT` event and first
presented scene. Overlapping spans must be counted only once.

With the same flag, the Android Three provider logs `ZX_THREE` with the GLES
renderer and version on the first nonempty 3D draw per context. Each such draw
logs monotonic nanoseconds, scene serial, target dimensions and mesh count.
The `linked` line gives the mask of built-in materials compiled on the shader
worker, its monotonic start in milliseconds and elapsed time. Count completed
swaps during that interval to check that the window kept updating.
Draws include offscreen preparation and cached pictures. Correlate them with
`ZX_FRAME` intervals to distinguish presentation from preparation. A draw alone
does not prove a swap or a visible change.

For an actual device investigation, resolve the device and foreground package
through the managed device inventory first. Record package version, installed
APK/source identity, Android version, process ID and the active exercise. A
package name ending in `.debug` does not establish that the installed manifest
is debuggable or profileable. Check that before choosing a sampling command.

Have the device coordinator collect a bounded Perfetto trace with application
tracing for that exact package and `gfx`, `view`, `sched`, `freq` and `dalvik`
events. Preserve the current activity and session: no navigation, input,
restarts or frame-stat resets are needed for a passive capture. Keep visible
desktop capture and mouse consent separate. Combine the runtime trace section
with platform thread scheduling, SurfaceFlinger and GPU events. The legacy
Canvas sections cannot measure the GPU capture path; absence of a paint section
does not mean that the SurfaceView received no scene.

An existing `dumpsys gfxinfo` aggregate can describe prior activity, but it is
not a controlled profile of the current exercise. Compare fresh bounded
windows of the same exercise and workload before claiming an improvement.
Do not infer phone performance from desktop compiler benchmarks or treat a
failed profiler launch as collected evidence.

Build the current canonical tree using the owning application's Android build
instructions through `desktop_run`. Coordinate shared source freezes and the
performance lock before building or timing. The device coordinator owns
installation and verification of the resulting APK.
