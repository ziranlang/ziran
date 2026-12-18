# Windows compiler hosts

Cross-compile the Windows SDK on Linux with MinGW-w64.

```sh
make -j1 windows
```

Keep `ziran-compile.exe`, `ziran-run.exe` and the provider DLL import library
`libziran-run.a` in the SDK’s `build/` directory. Set `ZIRAN_ROOT` to select
another SDK root.

| Variable | Tool |
| --- | --- |
| `ZIRAN_CLANG` | Clang on the build host compiles LLVM IR to Windows COFF objects. |
| `ZIRAN_WINDOWS_CC` | MinGW-w64 on Linux, by default `x86_64-w64-mingw32-gcc`. |
| `CC` | Windows-native GCC, by default `gcc.exe`, when building on Windows. |

`--target native` selects the current host. `--target windows` selects Windows providers.

Paths and arguments cross the Windows API boundary as UTF-16 and use UTF-8 in
the shared compiler. Host interfaces in `src/platform/files.h` and `process.h`
cover canonical paths, file identities and stamps, binary files, mappings,
locks, temporary files, directory operations and child processes. Their POSIX
and Windows implementations retain the operating system's behavior. Shared
code does not emulate `fork`, `flock` or POSIX file metadata with no-op macros.
The clipboard implementation lives separately from the headless host.

The Windows runner accepts `--config FILE` or `ZIRAN_RUN_CONFIG` for a launch
configuration. Packaged image and provider paths are relative to that file.
Provider DLLs use the runner's exported ABI, and the application package can
move without rebuilding.

## Graphics over ANGLE

Graphical Windows builds draw through the shared GLES3 renderer
(`src/platform/gpu/`) unchanged: the Win32 window provider creates the HWND
and EGL surface, and ANGLE translates GLES3 to Direct3D 11. An occlusion
reveal reaches the UI loop as `PlatformExpose`, matching X11, so the
revealed frame is drawn fresh instead of re-presented. Headless tools
stay display-free — a build selects the window, renderer and clipboard
sources only when it has a UI.

Graphical builds load `libEGL.dll`, `libGLESv2.dll` and the scalar data
host's `sqlite3.dll` at runtime, so those files must sit beside the
executable. `tests/windows/toolchain.py` provisions them with the toolchain:
ANGLE headers at a pinned commit into the compiler's `include/`, the runtime
DLLs extracted from a pinned Firefox installer (which ships real ANGLE
libraries, unlike Chromium builds that link ANGLE statically) into `angle/`,
and import libraries generated with `dlltool` — ANGLE's from the committed
export lists in `tests/windows/angle/`, SQLite's from the export list in the
pinned `sqlite-dll-win-x64` archive, with `sqlite3.h` from the matching
amalgamation archive. A Linux cross build needs the same headers and import
libraries, so `tests/windows/toolchain.py --cross` provisions them into a
cache-local overlay sysroot — never the host's system directories, which
CI runners keep read-only — and `make windows` provisions it through a
stamp and adds its include and library paths before linking the graphical
runner.

Wine verifies this path as ANGLE over Wine's D3D11. Real Windows uses the
vendor's D3D11 driver, so pixel results observed under Wine are Wine-observed
and are labeled as such, never as real-Windows rendering.

`tests/windows/pixels.py` compares renderer pixels across hosts. Its fixture
(`tests/windows/scene_pixels.c`) draws one deterministic scene — rounded rect,
glyphs, a fixed image, an opacity blend, a circle clip, a nested transform, a
shadow, a CSS border box and a gradient — through the shared renderer on an
EGL pbuffer and dumps the frame as raw RGBA. The Linux leg runs the same
fixture under Mesa plus `tests/gpu_scene_test.c`, whose batching and damage
assertions stay X11-side (PE import thunks cannot carry `ld`'s symbol
wrapping). The comparison is bounded, and the bounds are stated: interior
pixels must match within a per-channel tolerance of 4, pixels beyond that are
accepted only on antialiased edges (Mesa and ANGLE assign different coverage
to rounded corners and circle clips) and only up to 1% of the frame. Geometry
shifts or interior color differences fail. Run it with:

```sh
make test-windows-pixels
```

Under Wine the fixture runs on a private X display and reports ANGLE over
Wine's D3D11 (Wine-observed). On real Windows the same script runs natively
and compares against the same Linux baseline.

## Input and text input

The window provider translates Win32 input into the same events the X11 and
web providers deliver: pointer moves, clicks and the wheel in physical
pixels, keyboard as X11 keysym plus UTF-8 text pairs, focus-driven resize
and close. Typed characters arrive through `WM_CHAR` with surrogate pairs
assembled, so astral characters surface as one key event.

IME composition renders inline in the shared editor. `WM_IME_SETCONTEXT`
strips the default composition window, `WM_IME_COMPOSITION` reads the
composition string, its caret and the converted segment through IMM32, and
every change surfaces as a `PlatformCompose` event. The shared UI draws the
composition at the caret with the converted segment underlined; keys are
ignored while a composition is visible, and the result string commits
through the regular text path. X11 keeps its input-method window
(`XIMPreeditNothing`), and the web and Android hosts report no composition,
so the contract stays inactive there.

## GUI checks

`--target native` builds and the runner (`ziran-run.exe`) both open real
windows on Windows. `tests/windows/gui.py` (`make test-windows-gui`) drives
both flavors headlessly through the driver in `tests/windows/gui.c` and a
minimal counter fixture (`tests/windows/counter/main.tsx`) whose window
title and label track a signal: the window appears with the reactive title,
posted clicks advance it (all input arrives as window messages — there is no
real pointer), a click outside the button is ignored, the frame survives a
resize and a cover/uncover round trip, closing exits cleanly, and every
pixel assertion reads the root window of a private X server. Like the pixel
test it runs under Wine on a private display and is Wine-observed. A fresh
prefix's first ANGLE draws compile the shader cache and present
progressively, so each flavor launches once bare before its driven run and
pixel probes wait for settled frames; a driven launch that still loses its
window open is retried once. The fixture's absolute geometry keeps the click
and pixel assertions exact whatever fonts the host resolves.

## Prebuilt C libraries

A `windows` block in `native.json` or `service.json` names the libraries it
links in `libraries`. Windows has no `pkg-config` for prebuilt libraries, so the
block can also name their folders: `includePaths` for headers and
`libraryPaths` for static or import libraries, absolute or relative to the
descriptor. Providers and native executables compile and link with them:

```json
{
  "register": "zx_game_register",
  "windows": {
    "sources": ["raylib_bind.c"],
    "includePaths": ["raylib/include"],
    "libraryPaths": ["raylib/lib"],
    "libraries": ["raylib", "opengl32", "gdi32", "winmm"],
    "linkFlags": ["-static"],
    "windowed": true
  }
}
```

`linkFlags` adds flags to the link of a native executable. `-static` keeps it
free of the toolchain's runtime DLLs, such as `libwinpthread-1.dll`; provider
DLLs already link statically. The accepted flags are `-static`,
`-static-libgcc`, `-static-libstdc++`, `-s`, `-Wl,--gc-sections`,
`-Wl,--strip-all`, `-Wl,--strip-debug`, `-Wl,--no-insert-timestamp` and
`-Wl,--large-address-aware`. List each option as a separate string.

`"windowed": true` marks a provider that opens its own window. A native
executable that uses it links for the Windows GUI subsystem (`-mwindows`), so it
starts without a console window. Its output still reaches pipes and files, but
a console that starts it does not show the output. Other targets never read the
`windows` block, so the key has no effect there.

## Local verification

On Linux, install MinGW-w64, Wine, Python 3.11 or later, and 7-Zip. Fetch the
pinned Windows-native GCC and Clang used by the test, outside the checkout:

```sh
python3 tests/windows/toolchain.py /tmp/ziran-windows-gcc
make -j1 test-host
make -j1 windows
python3 tests/windows/run.py --cc /tmp/ziran-windows-gcc/w64devkit/bin/gcc.exe \
  --clang /tmp/ziran-windows-gcc/llvm/bin/clang.exe
```

`make -j1 test-windows` performs the fetch, the build and this run in one
step, keeping the toolchain in the cache directory (`~/.cache` unless
`XDG_CACHE_HOME` is set) and the tools in `BUILD_DIR`.

Both downloads are pinned by version and SHA-256. The test creates an isolated
Wine prefix and removes it on completion. It runs the actual Windows compiler,
runner, Clang and GCC, including Unicode paths, binary streams, source
imports and declarations, failures, native builds, concurrent compilation and
relocated packages. No visible desktop is used. The Windows workflow requires
these prerequisites on the `build-native` runner and runs this same test.

`make test-host` runs the file and process contracts against the POSIX backend.
The Wine test compiles the same contracts with Windows-native GCC and runs them
against the Windows backend, including long and Unicode paths, file identity,
binary mapping, directory operations, lock contention, argument quoting,
environment inheritance and child exit status.

Native build output is staged in the compiler cache and published through the
file host interface. This permits Unicode destination paths even when the
external GCC linker uses ANSI filenames. The external toolchain and compiler
cache still need paths supported by that GCC distribution.

On Windows, point the same test at the installed GCC and Clang executables.

```powershell
python tests/windows/run.py --cc C:/w64devkit/bin/gcc.exe --clang C:/llvm/bin/clang.exe
```

Report native Windows and Wine results separately.
