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
