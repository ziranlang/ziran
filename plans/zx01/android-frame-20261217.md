# Android lane report, 2026-12-17

Session `agy-ziran-zx01-android-frame-bottlenecks-2` (this task), after the GPU
presenter lane merged into it. Scope: the Diary IME burst fix, the blank Print
dialog after scrolling, and the controlled Moto before/after.

## Blank Print dialog (GPU)

The blank is not reproducible on current master. Evidence, in order:

- The X11 GPU host renders a wheel-scrolled Print-style dialog correctly on a
  private Xvfb display (before/after pixel diff shows the body content moves
  and stays drawn).
- A temporary in-capture audit on the Moto (`capture_text` cull decisions,
  removed before commit) logged 268 culls across three swipes: every in-clip
  `Setting N` label passed, only genuinely off-clip labels were culled, the
  scrollport clip stayed correct, and label spacing stayed consistent. The
  Android capture cull is not the defect.
- A committed-build smoke on the Moto installed the example dialog app,
  rendered 44 frames across three swipes without a crash, and was uninstalled.

Per the coordinator directive the leftover old-Canvas partial paths are deleted
so every GPU frame captures the full scene with no fallback: `can_record_pan`,
`find_live_paints`, `RetainedPixels`, `requestPanFrame`, the retained frame
revision parameter and the pan/live paint parts. `paint_scene` keeps only
full-frame and capture-frame.

Regression test: `tests/ui/scroll_frame_dialog.tsx` plus the dialog case in
`tests/ui/scroll_frame_native.c` — touch swipes through a Print-style dialog,
asserting the body labels stay inside the captured scene. Passes under xvfb via
`tests/ui/scroll_frame.py`.

Committed and pushed as 58819761e ("Capture every Android GPU frame from the
full scene").

Pixel verification is outstanding and needs the Breeze lane: no live Breeze
session existed at report time; the finished task 5ff088dab owns the Pixel
install history (Breeze production 205, unsigned 2.1.69/206 blocked on the
official signer). Rebuild `breeze-local-gpu-arm64` from 58819761e, install on
the Pixel under the established signing rules, open Diary's Print settings,
scroll, and report whether the body blanks. If it still blanks with this
build, the difference is Pixel-specific (older 205 build or Adreno partial
update behavior) and shared code takes another round with that state.

## Diary IME bursts

Committed and pushed as 2c25d9b02 ("Coalesce Android IME text bursts into one
runtime update"). `TextPost` merges IME composition bursts into one
`runtimeText` call plus one frame request; `onBeginBatchEdit`/`onEndBatchEdit`
hold editor changes until the batch ends; `dispatchKeyEvent`,
`dispatchTouchEvent`, `onPause`, `onBackPressed` and `onEditorAction` flush
the pending batch first; editor restyling keeps one `EditorRun` per unchanged
range and rewrites only changed ranges.

Compile-verified through the APK build (javac clean). Moto smoke: tap, `input
text`, delete, back, then swipes — no crash, frames flowing. The
Perfetto-traced one-dispatch-per-burst proof belongs to the controlled
before/after run below.

## Controlled before/after (pending)

Ready to run on the Moto once builds are unblocked. The storage reserve has
cleared (162 GiB free), but every Breeze-shaped build now blocks on the
compiler: `./ziran build waozi/breeze/app.tsx --target zx01` segfaults at
current HEAD (a90c1f46e) in `flow_edge` ← `transfer` ← `lower_function` ←
`zx_encode_graph`, and the same tree's freshly built runner rejects freshly
compiled test images with "ZX01 invalid table index at byte 1124". Both
reported to the typed-core lane with the minimal repro and backtrace. The
committed tree at 58819761e passes the scroll-frame suite; the failures are
in the in-flight encoder/register work, not this lane's paths.

## Live demo (shown)

After the coordinator's cleanup swept work/dialog-scroll, the demo was
rebuilt and shown to the owner live on the desktop through a per-user
launcher (`xyz.ziran.dialogscroll` → `work/dialog-scroll/run-demo.sh`): the
Print-settings dialog with the scrollable body, the exact regression scene.
Wheel-scrolling the body shows content stays drawn. The Breeze-local Pixel
install (`xyz.waozi.inbe.local`) waits on the compiler fix.
