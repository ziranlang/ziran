# Windows

## Your first Windows app

A Windows app is a folder with three files: your TypeScript, a short
`ziran.toml` and a `build.bat`. You write no C and no headers.

### Install once

1. Turn on **Developer Mode** in the Windows settings. Ziran's source uses
   symbolic links, and Windows lets you create them only in this mode.
2. Install [Git](https://git-scm.com/download/win).
3. Download [w64devkit 2.12.1](https://github.com/skeeto/w64devkit/releases/tag/v2.12.1)
   (`w64devkit-x64-2.12.1.7z.exe`) and unpack it to `C:\w64devkit`. It
   contains the C compiler and `make`.
4. Download [LLVM-MinGW 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215)
   (`llvm-mingw-20261215-ucrt-x86_64.zip`) and unpack it to `C:\llvm-mingw`. It
   contains Clang.
5. Open **Edit environment variables for your account**. Add `C:\w64devkit\bin`
   and `C:\ziran` to `Path`. Add a new variable `ZIRAN_CLANG` with the value
   `C:\llvm-mingw\bin\clang.exe`. Leave the LLVM-MinGW folder out of `Path`,
   because it has a `gcc.exe` of its own.
6. Open a new Command Prompt, get Ziran and build it:

   ```bat
   git config --global core.symlinks true
   git clone --recurse-submodules https://git.waozi.xyz/ziran/ziran.git C:\ziran
   cd C:\ziran
   make compiler-windows
   ```

`make compiler-windows` builds the compiler. It also downloads the DLLs that apps
can need and checks them against `tools/windows/libraries.txt`. Run it again after
each update of Ziran.

### Or let Python fetch the tools

With Python 3 installed, steps 3 to 5 can be one command. Do steps 1 and 2, add
only `C:\ziran` to `Path`, and in a new Command Prompt run:

```bat
git config --global core.symlinks true
git clone --recurse-submodules https://git.waozi.xyz/ziran/ziran.git C:\ziran
cd C:\ziran
python tests\windows\toolchain.py
set PATH=%USERPROFILE%\.cache\ziran\windows-toolchain\w64devkit\bin;%PATH%
make compiler-windows
```

`toolchain.py` downloads the same w64devkit and LLVM-MinGW, checks them
against their SHA-256 and unpacks them into
`%USERPROFILE%\.cache\ziran\windows-toolchain`, with the `tar.exe` that comes
with Windows. Builds find GCC and Clang there by themselves, so `Path` and
`ZIRAN_CLANG` stay as they are. The `set PATH` line lends `make` to this one
Command Prompt. With Python from python.org, type `py -3` instead of `python`.

### The three files

[`examples/windows-app`](../examples/windows-app) is a complete project.

`main.tsx` is the app:

```tsx
import { signal } from "ziran";

const clicks = signal(0);

export default (
  <window title="Hello Windows" w={360} h={220} bg="#ffffff">
    <div padding={24}>
      <h1>Hello, Windows</h1>
      <p>Clicks: {clicks.value}</p>
      <button
        onClick={() => {
          clicks.value = clicks.value + 1;
        }}
      >
        Click me
      </button>
    </div>
  </window>
);
```

`ziran.toml` names the program and the file it starts with:

```toml
[entries]
hello = "main.tsx"
```

`build.bat` builds it. If something goes wrong, the window stays open so that
you can read the message:

```bat
call zx2exe . || pause
```

### Build it

Double-click `build.bat`, or type `zx2exe` in the project folder. The result is
in `build`:

| File                        | What it is                                       |
| --------------------------- | ------------------------------------------------ |
| `hello.exe`                 | Your app. It opens its window without a console. |
| `av_libglesv2.dll`          | ANGLE, which draws through Direct3D.             |
| `licenses\av_libglesv2.txt` | The licence of ANGLE. Pass it on with the DLL.   |

An app that uses `readData` or `writeData` also gets `sqlite3.dll`, and one that uses
the network, as every React Native app can, `libcurl-x64.dll`. To give your app to
someone, give them the whole `build` folder.

A program without a window gets a console and needs no DLL:

```bat
zx2exe main.ts -o out\hello.exe
```

`zx2exe` is short for `ziran build … --target windows`. It takes a project
folder, a source file or a `.zx` image, and works on Linux too.

If a DLL is missing from the SDK or was changed, the build stops and names the
file and the command that brings it back.

### Icon, version and publisher

```toml
[package]
name = "Hello"
version = "1.2.0"
publisher = "Your name"
icon = "icon.png"
```

Windows shows these for the `.exe`; other targets don't read `version`, `publisher`
and `icon` yet. All are optional. `icon` is a square PNG in the project, at least
256×256 pixels; the build makes the smaller sizes. People who download your app still
see the SmartScreen warning, because the publisher name is not a signature.

### Drawing on the CPU

```toml
[app]
renderer = "cpu"
```

Windows apps use the GPU through ANGLE and Direct3D 11 by default. Set
`renderer = "cpu"` to draw 2D scenes on the CPU and present them through GDI.
CPU builds can run without `av_libglesv2.dll`. Three views and custom fragment
shaders require the GPU renderer.

A `.zx` image built from the project keeps the setting, so `ziran-run` draws it on
the same renderer.

Set `ZIRAN_RENDERER=cpu` or `ZIRAN_RENDERER=gpu` to override the app setting at
startup. GPU mode requires `av_libglesv2.dll` even when overriding a CPU build.

### When your app stops

An app with a window has no console, so it writes its errors to a file beside
itself: `hello.exe` writes `hello-errors.log`. The file has the message, the
functions that were running and what your app printed with `console.error`. Each
start begins a new file, and a run without errors leaves none. In a folder where
the app can't write, such as `C:\Program Files`, there is no file.

To see errors at once while you work, start your app from a Command Prompt:

```bat
ziran run main.tsx
```

This needs the runner. Install Python 3 from the Microsoft Store, because the
build calls `python3`, and run `make windows` in `C:\ziran` once.

### Open a `.zx` file with a double click

`make windows` also writes `ziran-runw.exe`, the runner without a console of its
own. Let Explorer open `.zx` files with it. A program with a window then opens
only its window and writes its errors to `ziran-runw-errors.log` beside the
runner. A program without a window gets a console, as with `ziran-run.exe`. In a
Command Prompt, keep using `ziran-run.exe`: it waits for the program and shows
what it prints. When a double-clicked program fails (a missing file, bad CSS, an
uncaught error), a message box shows the first lines of the error and the path of
`ziran-runw-errors.log`, then the runner exits. A caller that gives the runner a
pipe or file never gets a box, and `ZIRAN_NO_ERROR_BOX=1` turns it off.
Programs whose launch configuration loads provider DLLs also
need `ziran-run.exe`, because those DLLs link against it by name.

### Later builds are quick

The first build compiles about a hundred C sources of Ziran, several at a time.
Ziran keeps the results in its own `build` folder, and those of your app and of its
modules in the `build` folders there. Each holds only the newest version. After a change
in `main.tsx`, a build only compiles your app and links. Another app that needs the
same parts of Ziran reuses them, too. A new version of Ziran or GCC, another setting
or a changed file makes the build compile what depends on it. To see what a build
reused, run `set ZIRAN_BUILD_TIMINGS=1` before it. `ZIRAN_BUILD_JOBS` lowers the number
of sources compiled at a time.

## Help with Windows

Merge requests for Windows are welcome. Hello-world windows, text, fonts, storage of
files, the clipboard, HTTP, web sockets and the parts that React Native needs are in
Ziran. The parts below still lack Windows code. A program that uses one stops while
it builds, with a message that names it.

### What is missing, in this order

Take the first free one. One part per merge request is best.

|     | Part                                                | What it needs                                                                                                                                                                                                                                                                                                                                                      |
| --- | --------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| 1   | Cryptography for `crypto`, `storage` and `graphics` | They call OpenSSL's `libcrypto`, which `make compiler-windows` doesn't fetch yet; `argon2id`, `ed25519`, `mldsa44` and `x25519` do, too. First look at which functions they call. Where Windows' own CNG (`bcrypt.dll`) gives the same results, use it. For the rest pin OpenSSL 3.5 or later, which `mldsa44` needs, in `tools/windows/libraries.txt`, like curl. |
| 2   | `process`                                           | Start programs with `CreateProcessW`, read their output while they run, stop them. `src/platform/windows/process.c` shows how to start one for the compiler, which waits for the end. The file functions in `files-host.c` and `file-host.h` use POSIX calls.                                                                                                      |
| 3   | `namespace`                                         | `posix.c` works with folder handles. `src/platform/windows/host.c` and `files.c` have most of the Windows equivalents. Locks and links are the difficult part.                                                                                                                                                                                                     |
| 4   | `qr`                                                | The scanner is shared. Missing are choosing a file, as in the `files` module, and reading a picture, as in `src/platform/windows/images.c`.                                                                                                                                                                                                                        |
| 5   | `assets`, `migrate`, `place`                        | Small: the program's own folder, opening files below a folder, and the time zone and region from Windows.                                                                                                                                                                                                                                                          |
| 6   | `desktop`, `image-folders`, `tray`                  | Windows shell calls: icons, the program for a file, drives, idle time, `Shell_NotifyIcon`.                                                                                                                                                                                                                                                                         |
| 7   | `terminal`                                          | ConPTY, and text through Ziran's own drawing instead of Pango.                                                                                                                                                                                                                                                                                                     |
| 8   | `camera`                                            | Media Foundation.                                                                                                                                                                                                                                                                                                                                                  |
| 9   | `pdf`, `print`, `paint`, `raster`                   | They use Cairo and Pango today. Please ask before you start.                                                                                                                                                                                                                                                                                                       |
| 10  | `ocr`, `server`                                     | `ocr` needs `process`; `server` needs Winsock.                                                                                                                                                                                                                                                                                                                     |
| 11  | AVIF pictures, 3D views, the game window of `host`  | libavif, the 3D renderer on ANGLE, and SDL. Please ask before you start.                                                                                                                                                                                                                                                                                           |

### A test that fails on Windows

`tests\windows\react_native.py` stops with "the wheel does not move the scroll" on
GitHub's Windows Server (run 51250558057, 23 December 2026). Everything before it works:
the page opens, a button takes clicks and a field takes text. The same page scrolls with
the wheel on Linux. The test posts `WM_MOUSEMOVE` and `WM_MOUSEWHEEL` to the window, while
the real pointer is elsewhere, so look first at what `WM_MOUSELEAVE` in
`src/platform/windows/window.c` does to the scroll that follows, and try a real wheel.

### How to add a part

A part belongs to a module, and each module in `modules/` is a repository of its own.
`websocket` is the smallest example, `device-secret` one with a file only for Windows.

1. Open `service.json` or `native.json` in the module. Add a `windows` block beside
   `native`:

   ```json
   "windows": {"sources": ["windows.c"], "libraries": ["advapi32"]}
   ```

   If the Linux file also compiles for Windows, name that file. Write a `windows.c`
   only for what really differs, and move the code that both need into a shared file.

   Every file of the module that the build needs, headers too, must also be in
   `hosts.include` in `zx-package.json`.

2. Use the wide Windows functions (`CreateFileW`, not `CreateFileA`), and convert text
   between UTF-8 and UTF-16 at that border.
3. A few C functions, such as `strndup`, are missing in MinGW. Put a replacement into
   `src/platform/compat.h` instead of into the module.
4. Keep keys and passwords in Windows' own protected storage, as `device-secret` does.
   Never write them to a plain file.
5. If Windows can't do something, return an error that says so. Don't pretend that it
   worked.
6. Add a small program or test that uses the part, and run it on Linux too, where the
   result has to stay the same.

### Test it

On your Windows computer, after `make windows` in `C:\ziran`:

```bat
python tests\windows\react_native.py
python tests\windows\run.py --cc C:\w64devkit\bin\gcc.exe --clang C:\llvm-mingw\bin\clang.exe
```

The first command opens one page with a text field, lists and a dialog, and uses it with
mouse and keyboard messages. The second one runs the compiler and the runner. With
`toolchain.py`, both programs are in the folder it names. Then start a program that uses
your part. Changes to drawing or text also need `tests\windows\text.py`.

### Send it

- Open the merge request on [git.waozi.xyz](https://git.waozi.xyz/ziran) in the
  repository you changed, against `master`. If you changed a module and Ziran itself, open
  one in each and link them. You don't have to update version pins; we do that when we
  merge.
- Write what works now, which Windows version and display scale you tested, and what you
  could not test. A screenshot helps for everything you can see.
- Keep other changes out, and add one line to `CHANGELOG.md` under “Unreleased”.
- GitHub builds and tests Windows after we merge, not for the open merge request. Your own
  test is the one that counts before that.

## Build the Windows tools on Linux

Cross-compile the Windows SDK on Linux with MinGW-w64, curl and unzip.

```sh
make -j1 windows
```

Keep `ziran-compile.exe`, `ziran-run.exe`, `ziran-runw.exe` and the provider DLL
import library `libziran-run.a` in the SDK’s `build/` directory. Set `ZIRAN_ROOT` to select
another SDK root.

| Variable           | Tool                                                                |
| ------------------ | ------------------------------------------------------------------- |
| `ZIRAN_CLANG`      | Clang on the build host compiles LLVM IR to Windows COFF objects.   |
| `ZIRAN_WINDOWS_CC` | MinGW-w64 on Linux, by default `x86_64-w64-mingw32-gcc`.            |
| `CC`               | Windows-native GCC, by default `gcc.exe`, when building on Windows. |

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

A graphical program loads `av_libglesv2.dll`, one DLL with ANGLE's EGL and GLES3
functions, `sqlite3.dll` if it stores data and `libcurl-x64.dll` if it uses the
network, as every React Native app can. `tools/windows/libraries.txt` pins them,
with the headers, by address and SHA-256. ANGLE comes from the
`Avalonia.Angle.Windows.Natives` package, SQLite from sqlite.org and curl, with
the libraries it contains, from curl.se.
`tools/windows/libraries.sh` puts the DLLs and their licences into `build/`, and
headers and import libraries into `build/windows/`. `make compiler-windows` and
`make windows` run it when a file is missing. If a module asks for another
package, set `ZIRAN_WINDOWS_PKG_CONFIG` to a pkg-config that finds it.

After linking, the compiler reads which DLLs the program imports. It copies the
pinned ones, after checking them again, and those that a provider names through
`libraryPaths`. DLLs of Windows itself stay out. On Windows, any other DLL is
taken from `PATH`; one that isn't there stops the build.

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

## Text and display scaling

DirectWrite turns text into glyphs, and the shared renderer draws them. The
Windows settings decide how the edges of letters look:

| Setting                            | Edges                                                                                                                     |
| ---------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| ClearType on                       | The red, green and blue stripes of a pixel each get their own share of the text color, in the order the display has them. |
| ClearType off                      | Gray.                                                                                                                     |
| “Smooth edges of screen fonts” off | Hard.                                                                                                                     |

Gamma and contrast also come from Windows, for the display the window is on. A
change in the settings reaches open windows at once.

Letters are kerned and joined to ligatures as the font asks, like in a browser.
`letter-spacing` takes ligatures apart. A letter that the font lacks comes from
another installed font.

A font list means its first font that is installed. These names stand for fonts of
Windows, as in a browser:

| Name                                       | Font                                                                                     |
| ------------------------------------------ | ---------------------------------------------------------------------------------------- |
| `system-ui`, `ui-sans-serif`, `ui-rounded` | The font of Windows' own controls: Segoe UI, or another one where the language needs it. |
| `sans-serif`                               | Arial                                                                                    |
| `serif`, `ui-serif`                        | Times New Roman                                                                          |
| `monospace`, `ui-monospace`                | Consolas                                                                                 |
| `cursive`                                  | Comic Sans MS                                                                            |
| `fantasy`                                  | Impact                                                                                   |
| `math`                                     | Cambria Math                                                                             |

Text without a font name, or with a list of fonts that are all missing, also gets
the font of Windows' own controls.

`@font-face` loads the font files packed with an HTML page: TrueType, OpenType, WOFF
and WOFF2. They go before an installed font of the same name.

Emoji keep the colors of their font.

Text is always gray in a layer with opacity, in a rotated or resized element and
in an animation that runs with `useNativeDriver`. Separate stripes would leave
colored edges there.

Sizes and positions in an app are layout units. At a display scale of 100 % one
unit is one pixel; at 150 % a window of 400 × 300 units has 600 × 450 pixels.
Letters and SVG images are drawn at this real size and never enlarged afterwards.
A window that moves to a display with another scale keeps its size in units.

`w` and `h` give the window's first size and the size it returns to. People can
drag its edges. Only `maximizable={true}` or `maximized={true}` gives it the maximize
button, the title-bar double-click and Win+Up; `maximized` also opens it maximized.
A maximized window fills the work area of its display, and the app's frames never
change the size that someone gave the window.
Windows 10 version 1703 or later is needed.

`tests/windows/text.py` checks all of this. It reads the pixels of drawn text,
compares a line with what DirectWrite lays out and draws by itself, checks the font
of each kind of list, loads font files, and opens windows at 100, 125, 150 and 200 %. On Linux it runs under Wine:

```sh
make test-windows-text
```

Wine's DirectWrite gives all three stripes the same value. A stand-in used only
by this test, `tests/windows/text_stripes.c`, supplies separate ones. On Windows
the test runs without it, with your own settings, and can save the pictures:

```bat
python tests\windows\text.py --pictures pictures
```

## Input and text input

The window provider translates Win32 input into the same events the X11 and
web providers deliver: pointer moves, clicks and the wheel in layout
units, keyboard as X11 keysym plus UTF-8 text pairs, focus-driven resize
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
free of the toolchain's runtime DLLs, such as `libwinpthread-1.dll`. Provider
DLLs, and programs whose providers name no libraries, already link statically.
The accepted flags are `-static`,
`-static-libgcc`, `-static-libstdc++`, `-s`, `-Wl,--gc-sections`,
`-Wl,--strip-all`, `-Wl,--strip-debug`, `-Wl,--no-insert-timestamp` and
`-Wl,--large-address-aware`. List each option as a separate string.

A program with a `<window>` starts without a console by itself. `"windowed":
true` marks a provider that opens its own window. A native executable that uses
it links for the Windows GUI subsystem (`-mwindows`), so it
starts without a console window. Its output still reaches pipes and files, but
a console that starts it does not show the output. Other targets never read the
`windows` block, so the key has no effect there.

## Local verification

On Linux, install MinGW-w64, Wine 10 or later, Python 3.11 or later, curl,
unzip and 7-Zip. Wine 9 is enough for `run.py`, but a bug in its shader
compiler leaves windows empty. Ubuntu 26.04 keeps `wineserver` outside of `PATH`, in
`/usr/lib/x86_64-linux-gnu/wine`; link it into `/usr/local/bin`. Fetch the pinned
Windows-native GCC and Clang used by the test, outside the checkout:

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
relocated packages. It also builds `examples/windows-app` with its `build.bat`,
in a folder with a space and an accent in its name, and checks which files come
out. No visible desktop is used. The Windows workflow on GitHub runs this same
test and then `tests/windows/gui.py`.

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
