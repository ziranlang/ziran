# Android frame diagnostics

The Canvas host uses Choreographer for foreground frames and a separate timer
for active background playback. Both execute the same portable ZX image.
Frame updates and display-list recording run on the Android UI thread.

When a touch handler publishes a scene, the host invalidates during input and
posts that display timestamp's service/frame update after traversal so the input
scene can be presented first, without dropping an animation update.
This applies to pointer down, movement, release, cancellation and intermediate
multi-touch contacts. A later input event that publishes no scene does not clear
the pending presentation. Only one update can be pending, and it runs even if
Android skips drawing. Detach and visibility changes cancel the posted update
along with the Choreographer callback; services and animations keep their normal
frame scheduling.
This ordering guarantee does not remove synchronous GLES readback or establish
a measured improvement in device latency.

The host exposes these Android trace sections when application tracing is
enabled:

| Section | Work inside the section |
| --- | --- |
| `ZX frame update` | Native frame callbacks, service polling and any resulting scene/layout update, including background playback |
| `ZX scene paint` | Native traversal and JNI Canvas recording for a whole scene or its static/scrolling ranges |
| `ZX live paint` | Native traversal and Canvas recording for the retained live-image range |

Sections use constant names, allocate no per-frame Java objects and close in
`finally` even when native execution throws. Android 10 and later check
`Trace.isEnabled()` first. Earlier supported Android versions use the platform's
trace enablement handling.

For an actual device investigation, resolve the device and foreground package
through the managed device inventory first. Record package version, installed
APK/source identity, Android version, process ID and the active exercise. A
package name ending in `.debug` does not establish that the installed manifest
is debuggable or profileable. Check that before choosing a sampling command.

Have the device coordinator collect a bounded Perfetto trace with application
tracing for that exact package and `gfx`, `view`, `sched`, `freq` and `dalvik`
events. Preserve the current activity and session: no navigation, input,
restarts or frame-stat resets are needed for a passive capture. Keep visible
desktop capture and mouse consent separate. Use the trace sections to separate
runtime/layout work, scene recording, live-image recording, RenderThread/GPU
work and collection pauses. Retained display-list playback can occur without
another `ZX scene paint` section.

An existing `dumpsys gfxinfo` aggregate can describe prior activity, but it is
not a controlled profile of the current exercise. Compare fresh bounded
windows of the same exercise and workload before claiming an improvement.
Do not infer phone performance from desktop compiler benchmarks or treat a
failed profiler launch as collected evidence.

Build the current canonical tree using the owning application's Android build
instructions through `desktop_run`. Coordinate shared source freezes and the
performance lock before building or timing. The device coordinator owns
installation and verification of the resulting APK.
