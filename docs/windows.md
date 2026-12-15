# Windows compiler hosts

The compiler, ZX-to-C translator and headless runner share their frontend and
runtime with the other hosts. Build their Windows executables from Linux with
MinGW-w64:

```sh
make -j1 windows
```

The final SDK tools live in `build/ziran-compile.exe`, `build/zx2c.exe` and
`build/ziran-run.exe`. `build/libziran-run.a` is the import library used when
building application provider DLLs. Keep the tools in the SDK's `build` folder;
the compiler discovers the SDK from its own executable. `ZIRAN_ROOT` can select
an explicit SDK root.

`ZIRAN_WINDOWS_CC` selects the build-machine cross compiler for Make. Inside a
Windows compiler process, `CC` selects a **Windows-native** GCC, defaulting to
`gcc.exe`. The `native` target uses the current host, while the `windows` target
explicitly selects Windows provider definitions. A Linux compiler building the
Windows target uses `ZIRAN_WINDOWS_CC` and defaults to
`x86_64-w64-mingw32-gcc`. These are separate toolchain selections.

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
move without rebuilding. Window rendering still requires a Windows graphical
provider; the tools report that requirement explicitly.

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
pinned Windows-native GCC used by the test, outside the checkout:

```sh
python3 tests/windows/toolchain.py /tmp/ziran-windows-gcc
make -j1 test-host
make -j1 windows
python3 tests/windows/run.py --cc /tmp/ziran-windows-gcc/w64devkit/bin/gcc.exe
```

The download is pinned by version and SHA-256. The test creates an isolated
Wine prefix and removes it on completion. It runs the actual Windows compiler,
translator, runner and GCC, including Unicode paths, binary streams, source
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

For native Windows verification, use the built SDK with Python and a native
GCC, then run the same test directly:

```powershell
python tests/windows/run.py --cc C:/w64devkit/bin/gcc.exe
```

A Wine result is evidence for Wine. Native Windows verification must be
reported separately after running on a real Windows host.
