# M2 · Native Windows UI for ZX applications

**Goal.** Build the unchanged `examples/counter.tsx` into `counter.zx` once.
Compile that image into `counter.exe` and run it in a Win32 window with
Direct2D drawing and DirectWrite text. A click on `+1` must run the original
ZX callback and update the displayed count through the shared UI engine.

## Build contract

```text
counter.tsx → compiler and linker → counter.zx (ZX)
                                      ├─ ZX runner → shared UI → platform host
                                      └─ zx2c → C compiler + ZX runtime + Windows UI host → counter.exe
```

Use the existing ahead-of-time build. `zx2c` emits C from the verified image.
The generated executable embeds the image, binds compiled functions and uses
its runtime metadata. Keep the same program, imports, resources and view on
all targets. Do not add a TSX-to-Win32 compiler, a second widget tree, a
WebView, or a launcher that merely starts an interpreter.

From the SDK root on Linux, reproduce the current failure and use the same
commands as the acceptance test after implementation.

```sh
out=$(mktemp -d)
./ziran build examples/counter.tsx -o "$out/counter.zx"
./ziran inspect "$out/counter.zx"
sha256sum "$out/counter.zx"
./ziran build "$out/counter.zx" --target windows -o "$out/counter.exe"
```

On Windows, copy the same `counter.zx` into the SDK's `build` directory and
use the native toolchain from PowerShell. See `docs/windows.md` for SDK and
GCC setup.

```powershell
Get-FileHash .\build\counter.zx -Algorithm SHA256
.\build\ziran-compile.exe build .\build\counter.zx --target native -o .\build\counter.exe
if ($LASTEXITCODE -eq 0) { .\build\counter.exe }
```

`native` selects the build host. On Linux it produces a Linux executable.
`windows` selects the Windows target for cross-compilation. Record the image
SHA-256 on both machines to confirm that both builds consumed the same bytes.

## Keep the Windows host independent of code generation

Continue M2 with the current `zx2c` build. Keep its integration limited to
binding compiled functions and starting the shared runtime. Make only the
changes required to build and launch the Windows executable. Defer new C
emitter optimizations and backend redesign to the
[ZX implementation and migration plan](zx04/README.md).

Keep Win32 events, DPI, Direct2D, DirectWrite and resource ownership behind
`src/platform.h`. The host must receive runtime events and drawing commands
through shared interfaces. It must have no dependency on generated C symbols,
`zx2c` headers or compiler internals. A future native backend should be able to
replace the code generator without changing the Windows host or UI tests.

## Where to implement M2

The counter image has a view and no app-specific native imports. In the
Linux baseline, `zx2c` emitted bindings for all eight application functions.
The native build of that image opened a 220 × 140 window titled `counter`
from a directory containing only the executable. The Windows build of the
same image currently stops in `driver_native` with
`the Windows target requires a native window provider`. The `windowed` flag
selects the GUI subsystem. It cannot supply a renderer or event loop.

1. **Select the host at link time.** In `src/compiler/build.c`, use
   `driver_ui_core_sources` for the shared UI. Split out the POSIX data and
   X11 dependencies before enabling Windows views. Select the Windows UI
   sources and required system libraries only for graphical builds. Keep
   headless tools and console programs free of display dependencies.
2. **Keep the existing startup and UI lifecycle.** Trace `src/zx2c/host.c`
   through `zx_native_bind`, `zx_start` and `zx_ui_run` in `src/zx/ui/host.c`.
   Resolve data preparation and optional X11 hooks through the appropriate
   host interfaces. Keep unsupported features explicit. Removing the guard
   alone will still select Linux code.
3. **Implement the Windows side of `src/platform.h` under `src/platform/windows/`.**
   Own the HWND, message queue, timers, DPI conversion and drawing resources.
   Translate paint, resize, pointer, keyboard and close messages to the shared
   platform events. Honor `platform_poll` deadlines and wakeups. Leave layout,
   hit testing, focus, signals, callbacks and invalidation in `src/ui/` and
   `src/zx/ui/`. The host draws the supplied scene and knows nothing about a counter.
4. **Use the Direct2D module boundary.** Follow `modules/direct2d/README.md`
   for the Windows system interfaces. Use DirectWrite for both measurement and
   drawing with matching font and DPI settings. Verify ClearType on an opaque
   Windows target with smoothing enabled. Respect system settings. Handle
   resize, render-target loss and cleanup. Keep reusable C99 API work in
   `modules/direct2d`, separate from Win32 window ownership. The portable WIC
   bitmap tests alone establish neither glyph rendering nor window support.

The Windows ZX runner is a separate execution path. Its current graphical
checks live in `src/zx/runner.c` and `src/compiler/run_image.c`. Share the
Windows host when wiring that path. Report runner support separately from
the native executable. Keep one application image for both.

## Acceptance checks

- [ ] Verify that the Windows host compiles without generated application
      sources or `zx2c` headers. Link it into the current native executable.
      Record any necessary emitter changes separately from host changes.
- [ ] Extend `tests/windows/` with an image-first build and a bounded GUI test.
      Launch the GUI executable from a clean directory without the TSX source,
      a sibling `.zx`, or a separate runner. Verify the GUI subsystem and exit code.
- [ ] On Windows, observe `count: 0`, activate `+1` twice and observe `count: 2`.
      Click outside the button and confirm the value stays at 2. Resize, cover
      and expose the window, then close it cleanly. Check text alignment and
      pointer coordinates at 100% and 150% scale on a private test display.
- [ ] Run `examples/two-counters/main.tsx` through the same image-first path.
      Confirm the counters start at 0 and 10 and change independently.
- [ ] Recheck the same counter image on Linux and run the existing Windows
      host and provider tests in `docs/windows.md`. If the public Direct2D
      surface changes, extend `tests/coverage/direct2d/` and run
      `npm run coverage:direct2d`. Distinguish Wine results from real Windows
      rendering and ClearType verification.
- [ ] In the PR, include commands, image hash, toolchains, Windows version,
      display settings and observed results. Identify which application and
      module functions compiled, which ran interpreted and which operations
      used system libraries. List unsupported features and unverified targets.

Read [ZX specification](zx/image.md), [native compilation](../docs/architecture.md#native-compilation),
[Windows hosts](../docs/windows.md) and [module compatibility](../modules/compatibility.md)
before editing. Record implemented behavior in Unreleased and retire this plan
when the checks pass.
