# Android React Native vs ZX grid benchmark — failure diagnosis and result

Task: the Android benchmark run (desktop_run `8bbb1c1d…`) failed its ZX side with
`GridProbe IllegalStateException Wrong grid for pattern -1 at Rect(0, 53 - 504, 557): 0, 0`.
Fix the root cause, keep pixel checks strict, produce the full valid report.

## Root cause

`GridProbe.java` read the grid through `PixelCopy.request(Window, …)`. The ZX app
composites its frames into a child `SurfaceView` (`gpuSurface` inside `SceneView`);
a window surface never contains SurfaceView content, so the window readback never
shows the grid: on this device the copy kept failing (bitmap stayed zeroed) and the
baseline check threw `Wrong grid for pattern -1 … 0, 0`. The React side passed
because its content lives in the window surface.

The runtime was never at fault. Device instrumentation (Android-gated, since
removed) proved the GL side correct end to end:

- `present force=0 draw=1` on every post-tap frame — `gpu_renderer_draw` runs and
  `eglSwapBuffers` fires (skip-swap hypothesis refuted).
- Scene model correct at capture (`rect65 = 00f09532` after the tap), quad 65 at
  (120,120)-(144,144), vertex color (0.941, 0.584, 0.196) = #f09532.
- Partial-repair scissor lands exactly on the changed cell: `physical=(209,1169 45x45)`.
- Taps flip the model through all three delivery paths (sendPointerSync,
  dispatchTouchEvent, direct runtimeTap JNI).

The first diag probe pass read the corner pixel shared by cells (5,5)/(6,6) — a
probe-side sampling error that made a healthy render look stuck; the committed
probe samples every cell center of the readback rect, which is correct once the
readback targets the renderer SurfaceView.

## Fix (working tree, uncommitted at diagnosis time)

`tests/benchmarks/react-native/GridProbe.java`: walk the content view for a
`SurfaceView` whose bounds contain the grid; when present, `PixelCopy` the
SurfaceView with the grid rect offset into its own coordinates, else fall back to
the window. `tests/benchmarks/react-native/README.md` documents the readback
source rule. No runtime or app source change is needed.

## Verification

- Desktop harness (grid.mk → grid-native) rebuilt and runs after every revert,
  proving the shared tree compiles clean.
- On the Moto (ZE2223BQZT, Android 9, armeabi-v7a) the benchmark-identical probe
  passed all 8 patterns × 5 samples with strict exact-color checks
  (INSTRUMENTATION_CODE: -1 = RESULT_OK, 40 timings).
- The temporary instrumentation was removed before measurement so the numbers are
  clean; all shared files byte-match HEAD; remaining dirty files are owner WIP.

## Coordination

Sibling assignment android-remove-aot-diagnostics-0700 (broken AOT load in the
typed control run) handled: shared instrumentation removed, cleanup reported to
source_task 5326c5ea… The Shovey source-freeze marker had already been archived
(killed 04:17) when the last Android-gated diagnostics were removed at ~04:25.
