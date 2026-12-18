# Windows native window provider over the shared GLES3 renderer

**Goal.** The same unchanged `.zx` image opens a real Win32 window on
Windows and draws through the shared GPU renderer that Linux already uses.
One window provider, one renderer, one scene path; no WebView, no second
widget tree, no Direct2D fork of the drawing code.

## Where things stand

- `src/platform/gpu/renderer.c` is the platform-neutral GLES3 renderer
  (711 lines: shaders, scene, damage, `GpuRenderHost` callbacks for
  `three()`, `buffer_age`, `damage_region`).
- `src/platform/x11/gpu.c` (191 lines) is the only host glue: GLX context,
  swap, and the `GpuRenderHost` forwarding to the shared renderer.
  `x11/gpu_text.c` caches rendered text masks as `GpuImage`s.
- `src/platform/windows/` has files, process, environment, clipboard and
  the provider DLL ABI (`providers.h`) — but no window, no GL, no input.
- `driver_native` still refuses graphical Windows builds with
  `the Windows target requires a native window provider`.

The plan replaces the Direct2D direction in
[2026-12-15-windows-zx-ui.md](2026-12-15-windows-zx-ui.md) section 4:
ANGLE gives GLES3 on D3D11, so `src/platform/gpu/` compiles for Windows
unchanged and both targets run identical drawing code.

## Slices

1. **Window and EGL surface.** Win32 provider under
   `src/platform/windows/window.c` + `gpu_egl.c`: HWND, message loop,
   per-monitor-DPI awareness, `platform_poll` deadlines and wakeups;
   ANGLE `libEGL.dll`/`libGLESv2.dll` (pinned SHA-256, fetched beside the
   toolchain by `tests/windows/toolchain.py`, documented in
   docs/windows.md); EGL context on the HWND, swap with
   `EGL_BUFFER_AGE_EXT`, forwarding `buffer_age` and `damage_region` into
   the shared renderer exactly like `x11/gpu.c`. Select the Windows UI
   sources and system libs only for graphical builds
   (`src/compiler/build.c`), leaving headless tools display-free.
2. **Renderer bring-up.** Compile `src/platform/gpu/*` for Windows with
   `GLES3/gl3.h` resolved to ANGLE's headers. The scene, damage and
   three-snapshot code stay untouched. Bounded pixel comparison of a
   fixture scene against the Linux baseline under Wine on a private
   display, stated as Wine-observed (ANGLE → D3D11 → Wine's D3D11),
   never as real-Windows rendering.
3. **Input and text input.** Pointer (move/down/up/wheel with
   DPI-correct physical pixels), keyboard (vkey → shared key events),
   focus, resize, close → shared platform events; `src/ui/text_input.h`
   over `WM_CHAR`/`WM_IME_*` with composition underlined segments,
   caret owned by the shared UI as on X11.
4. **Fonts and text.** DirectWrite font matching for the roles
   `X11TextFont` fills today, glyph masks rasterized grayscale into the
   existing mask cache (`GpuImage` upload), measurement and drawing from
   the same font and DPI. ClearType stays out until the grayscale path
   is verified; wire `text_field` through the same masks.
5. **Wiring and gates.** `--target native` and the ZX runner both open
   windows on Windows; `tests/windows/` grows an image-first build plus
   bounded GUI checks (window appears, click advances a counter,
   close exits cleanly) driven headlessly like the rest of the suite;
   docs/windows.md records the ANGLE fetch and the Wine-vs-real-Windows
   distinction.

## Rules carried over

Keep everything behind `src/platform.h` and the provider boundary; the
host knows scenes, not applications. Reusable C99 API work that is not
Win32-specific stays in shared code. Commit per slice, each slice keeps
`make check`, `make windows` and the Wine suite green, and GUI tests
never touch the real desktop (private displays only).

## Acceptance checks

- [ ] Counter image builds once; `ziran-compile.exe build counter.zx
      --target native` opens a window on Windows and on Wine; click `+1`
      twice → `count: 2`, outside clicks ignored, resize/cover/expose
      redraw correctly, clean close.
- [ ] Fixture scene pixels match the Linux renderer within a stated
      tolerance under Wine; differences named, not averaged away.
- [ ] Text renders with correct shaping for the Latin range, IME
      composition visible, DPI 100% and 150% layouts correct.
- [ ] Linux behavior unchanged: `make check`, GUI benchmark suites, and
      the X11 damage/buffer-age path untouched by the Windows slices.
- [ ] The old plan's Direct2D section is retired in its file once this
      plan's slice 1 lands.

## Slice report — 2026-12-18

**Landed.** Slices 1-4 (12845f3a6, 7093b077c+f7eef3cb5, 92f757f14,
b2e90b2fe) were absorbed into the rev-2 landing (b5f1ddaf2); slice 5 is
pushed as 181bc2fd9: the graphical runner (WINDOWS_UI_HOST mirrors
build.c's driver_ui_core_sources under the runner's ZIRAN_UI prepare),
toolchain.py --cross ANGLE provisioning through .angle-cross.stamp,
tests/windows/gui.py headless checks for both flavors (window, posted
clicks, ignored outside click, resize, cover/uncover, WM_CLOSE; input
only as window messages, pixels only from a private X server's root),
WM_PAINT → PlatformExpose parity, run.py staging of the ANGLE runtime
DLLs plus file-based output capture, and driver capture windows so the
pixel checks never race the cover or WM_CLOSE.

**Gate on the export (committed-state) build.** make windows ✓; pixels.py
✓ (ANGLE/D3D11 fixture within stated bounds); gui.py ✓ both flavors after
one more fix — the suite caught slice 4's landed fonts.c regression:
NATURAL rendering reports coverage through the ClearType 3x1 texture, so
rasterizing into the 1x1 alias texture returned empty bounds and no
glyph ink ever reached the label; slice 5 averages the three subpixel
bytes into one grayscale byte. The committed-state gate caught it; the
worktree build still carried the uncommitted fix and looked green.

**CLI suite (run.py) blocked outside this lane.** Every step passes
through the relocated-package launch; providers.py's first step dies
with `ZX01 invalid table index at byte 312` — the committed compiler's
self-verification rejecting its own provider image. Same class as
windows.yml CI 7595/7599 (byte 12004 on examples/core/app), attributed
by the zx01 lane as compiler-realm; this lane's files are inert for it
(runner.c is `#ifdef ZIRAN_UI`-guarded; fixture images byte-identical
from both compilers). Rerun once the compiler table fix lands.

**Wine pipe trap root-caused.** The CLI suite hung 240 s at the first
`--call` because the first graphical process in a fresh prefix makes
Wine spawn explorer.exe /desktop, which inherits that process's pipe
handles and never closes them; run.py now captures through files, as
gui.py already did. Verified by pipe-inode holder dump.

**Input-wake verification (main-gpu-input-wake-1218-1).** Measured on
Xvfb with an XTEST click and an in-process XGetImage box sampler, Wine's
GetTickCount domain calibrated through a stamped motion:
XTest→WM_LBUTTONDOWN ±2 ms — the message pump is event-driven
(MsgWaitForMultipleObjectsEx wakes on input; no poll grid);
down→eglSwapBuffers return 1-5 ms — when idle, committed host.c draws in
the same iteration (idle leaves next_frame stale-past). Clicks carry no
PlatformWake on either platform, so a click arriving mid-cadence waits
out the remainder of the 16 ms tick; the GPU/UI lane's uncommitted
host.c change (zeroing on `event & ~PlatformMove`) covers that case and
is theirs to land. Glyph-visible latency totals 15-32 ms; the residual
13-32 ms is Wine's D3D11→X11 present pacing after eglSwapBuffers
returns — outside app code, identical for both flavors, unchanged by
eglSwapInterval 0 vs 1 (x11/gpu.c and windows/gpu.c both set interval 1,
so the present path is at parity). Probe: work/windows/tmp/latency.
