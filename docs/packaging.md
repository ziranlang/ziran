# Packaging

On Linux, choose your outputs in `ziran.toml` and run `ziran` from the
project directory. This example builds `build/hello.zx` once, then uses it
for a native executable and a Windows executable.

```toml
[entries]
hello = "main.ts"

[build]
converters = ["zx2native", "zx2exe"]
```

`ziran build .` and `ziran build PROJECT` use the same configuration. Each
entry goes through the converters in the listed order. Add `zx2wasm` for the
browser or `zx2apk` for Android. Selecting `zx2apk` sets the distribution
for the Android edition when building the image. `ziran build . --target zx`
builds just the portable images. `ziran run build/hello.zx` runs one directly.

The Linux launcher uses Python 3.11 or newer for project configuration.
It downloads only the selected converter programs on first use. The SDK pins
[the commit and SHA-256 of each image](../tools/converters/pins.json).
They lie in `build/tools/converters` of the SDK and work offline. It verifies
the bytes each time before running them, and fetches a damaged or outdated file
again. Each target still needs its host toolchain.
App libraries remain separate and use `ziran.lock`.

Each converter has its own source, tests and runnable image in
[`zx2asm`](https://git.waozi.xyz/ziran/zx2asm),
[`zx2native`](https://git.waozi.xyz/ziran/zx2native),
[`zx2exe`](https://git.waozi.xyz/ziran/zx2exe),
[`zx2wasm`](https://git.waozi.xyz/ziran/zx2wasm) or
[`zx2apk`](https://git.waozi.xyz/ziran/zx2apk).

For a standard Android APK, select the direct distribution when creating the
image. Use that same file for every target. If you already have a compatible
image, start with the converter commands.

```sh
ZIRAN_DISTRIBUTION=direct ./ziran build examples/counter/main.tsx -o build/counter.zx
./ziran zx2asm build/counter.zx -o build/counter.s
./ziran zx2native build/counter.zx -o build/counter
./ziran zx2wasm build/counter.zx -o build/counter.wasm
./ziran zx2apk build/counter.zx -o build/counter.apk
./ziran zx2exe build/counter.zx -o build/counter.exe
```

Use `ziran run build/counter.zx` to run the image directly. Each converter is
also available as a standalone command after `make install-cli`.

`zx2asm`, `zx2native`, `zx2wasm` and `zx2apk` take one saved `.zx` and an optional
`-o OUTPUT`. Relative paths start in the caller’s directory. Omit `-o` for the
packager’s default name under `build/`.

- `zx2asm` emits the optimized assembly for the application on Linux with Clang and LLD.
- `zx2native` uses `ziran build --target native` for the current host.
- `zx2wasm` uses `ziran build --target web` with `ZIRAN_WEB_AOT=1`. It compiles
  the saved program into the WebAssembly engine. Serve the generated HTML,
  JavaScript, `.wasm`, `-web.zx` and other companion files together. The output
  name can be a stem or end in `.wasm`. Whole-program compilation requires a
  fixed C engine and rejects websites, resumable calls and native profiles.
- `zx2exe` uses the [Windows toolchain](windows.md) and writes required DLLs
  beside the executable. It also accepts a source file or project folder.
- `zx2apk` runs `android/build.sh build` without installing. Keep the image under
  a project with `ziran.toml` or a Git root. The distribution and payment
  capability embedded in the image must match the Android edition and settings.
  A mismatch fails the build. Conversion never rewrites the image or recompiles
  its original source.

Run `tests/zx-image/converter-project.sh` for download and cache checks.
With all four toolchains available, run `tests/zx-image/converters.sh` to
package a saved image after deleting its source. Add `--project` to test the
same outputs through `ziran.toml`.

The Android script uses the SDK and NDK, builds the native providers listed by
the linked app and signs a development APK by default. Projects can supply an
Android manifest and resources through `ZIRAN_ANDROID_MANIFEST` and
`ZIRAN_ANDROID_RES`. Use the app's own Android build script when it has one.
An app whose manifest names one of Android's own themes (`@android:style/…`) gets a
start window with its icon. Name a theme of your own to choose another one.
Rebuild previously generated scene images from their original source on the
current compiler. Keep the package ID, Android application ID and app signing
identity when upgrading an existing installation.

Native sources compile in parallel, four at a time unless
`ZIRAN_ANDROID_JOBS` sets the number. Each compiled object stays in the
[build folder](compiler-cache.md) of its module, so later builds recompile only
changed sources.

Direct and F-Droid builds support `ZIRAN_ANDROID_COMPRESSION=maximum`, which
uses `7z` for stronger compression of the app image, DEX and native libraries.
The default is `ZIRAN_ANDROID_COMPRESSION=standard`.

Set `ZIRAN_ANDROID_EDITION=gplay` to build with Google Play Billing using
Gradle 8.13. Set `ZIRAN_ANDROID_GRADLE` to the Gradle executable if needed.
For an unsigned Play bundle, use build mode with `ZIRAN_ANDROID_SIGNING=unsigned`
and set `ZIRAN_ANDROID_BUNDLE` to the output `.aab` path.

A host service can list exact Maven libraries in its `service.json` as
`"android": {"maven": ["group:artifact:version"]}`. When the image uses such a
service, Gradle 8.13 packages the app with those libraries, their manifests,
resources and native code. The F-Droid edition and maximum compression refuse them.

An optional `ZIRAN_ANDROID_RECEIPT` names a JSON file relative to the staged
assets directory. The builder adds the linked `app.zx` file name, byte count
and SHA-256 under `runtime` and preserves the other receipt fields.

## Project dependencies

Add `[dependencies]` to the project's `ziran.toml`. The table maps published
names to `latest` or an exact 40-character Git commit from the registry.

```toml
[dependencies]
"ziran/mui" = "latest"
"ziran/i18n" = "7d8816d636f35eaf903d95f0052de232c8756167"
```

`[imports]` maps exact source specifiers to SDK packages or individual entries.
Each target must exist in the locked graph. A bare name does not cover its
subpaths. The compiler, linker and installed declaration checker use the same
mapping for imports, re-exports, type references and literal `import()` calls.

```toml
[imports]
react = "ziran/react"
"react-dom" = "ziran/react/dom"
"react-dom/client" = "ziran/react/client"
```

`[globals]` supplies names that existing code uses without importing them.
Each name maps to the package entry that exports it. A project source that
uses the name and does not declare it receives that export, together with a
type or namespace types exported under the same name. A local declaration
takes precedence. Sources inside installed packages always import explicitly.

```toml
[globals]
homedir = "ziran/process/os"
```

For an SDK under development, `[sources]` can name Git repositories relative to
the project, for example `"ziran/react" = "../../../modules/react"`. Supply exact
commits in `[dependencies]` for these packages and for any of their peers marked
`latest`. Transitive exact pins come from `zx-package.json`. Both `update` and
`install` read committed files at those revisions into `modules/`.
The lock records their SHA-256 hashes. A package locked this way, or linked from a
checkout, also gives its other files by name, such as `ziran/bytes/buffer.c`; an
installed image gives only its published entries. A fully source-pinned graph installs
offline when the specified Git objects are available. Use published dependencies
for projects that will themselves be published to the registry.

Run `ziran update` from the app directory. It takes one snapshot of the
registry’s latest index per package owner. Each index entry names an
exact commit and the SHA-256 of that commit’s manifest. Published packages
specify exact transitive commits.
If two packages request incompatible commits of the same module, update
reports the conflict and preserves the previous installation.

When a module changes its package name, pass `--retire-latest OWNER/OLD-NAME`
to `tools/packages/cohort.py publish` for the cohort with the new name. The
same latest index generation adds the new package and removes the old entry.
Existing lockfiles can still install their exact old versions. Use `--dry-run`
to check the current cohort and see the planned retirement.

Commit `ziran.toml` and `ziran.lock`. The project's `.gitignore` should contain
these entries.

```gitignore
/modules/
/ziran.local.toml
```

Run `ziran install` after cloning or changing branches. CI should run the same
command before compilation. Ziran downloads the exact locked revisions and
checks each manifest, ZX image, declaration, host file and asset with SHA-256
before replacing `modules/`. A package with a single entry image installs as
`modules/OWNER/NAME.zx`, such as `modules/ziran/audio.zx`. A package with
multiple images keeps its own folder, for example `modules/ziran/love/love.zx`
and `modules/ziran/love/ui.zx`. Imports keep their published names, including
`ziran/audio` and `ziran/love/ui`.
The folder `modules/OWNER/NAME/` also holds the package's manifest, declarations,
assets and platform provider inputs. `modules/` has one copy of each package, in the
version of the lock. An update replaces the packages that changed and removes those
that the lock no longer names. An older or newer layout reads as out of date until
`ziran install` replaces it. Build and run use the installed files offline.
The inspector presents language-agnostic ZX identities such as
`modules/ziran/audio.zx`, with C source origins or C host bindings when recorded.
Stored linker IDs and language declarations are compatibility metadata, not
module implementation labels.
Downloads are collected and checked in `modules/.install` first. An install that was
stopped leaves the old packages in place, or the next install finishes it.
`ziran clean` keeps `modules/` while removing build output.
The package commands need `curl` and `tar`. For private packages, set
`ZIRAN_GITEA_TOKEN` or put a read token in
`${XDG_CONFIG_HOME:-$HOME/.config}/ziran/package-token`.

Import core UI bindings and host calls such as `focus`, `KeyEvent`, `service`
and `native` from `ziran`. The `ziran/ui` and `ziran/host` names identify
published packages. Use an explicit entry such as `ziran/ui/popover` if a
package has no default entry.

Compiled entries share dependencies by their module paths within the installed
package layout. A shared module initializes once, preserving its exported state,
function and resource identities. Linking conflicting compiled copies fails.
In a package image every file is known by its package and path, such as
`package://ziran/react/react.c`. An app that uses several entries of a package, or
other packages built on it, gets each file once, with one state. A package linked
from a checkout replaces the copies in installed packages. An app's own files
never belong to a package.

A package image compiles each of these files on its own. Its
C code keeps its own `errno`, floating-point environment and `atexit` list there,
which only a C `main` runs. A `longjmp` can leave such a file, but it stops with
an error when it starts in a callback that the file called. A `longjmp` through
`zxv_call` is lost without an error; return a value there instead. JSON and the Python
standard library always come from the SDK that builds the app. When a package holds
a copy whose exports no longer fit, the build names it, so you can update it.

When building an application, the linker follows its entry exports, initializer
side effects and live references through source and compiled modules. It drops
unused declarations and compacts the module, function, string and resource
tables. A regular library keeps its public interfaces for future importers.

Build a library with `./ziran build feature.tsx --external-packages -o feature.zx`
to leave package implementations to the importing app. Distribute `feature.zx`
with `feature.zx.d.ts`. The library retains relative imports and resources and
records the names and types of the package exports it needs. The host resolves
those entries using its own package configuration at link time. Missing or
incompatible exports fail the build. This form requires a source entry with
named exports and cannot run independently.

Import a published entry as `ziran/mui/checkbox`. A package name by itself
selects its `index` entry, an entry named after the package slug, or its only
entry. A published resource keeps its path and extension, for example
`import "ziran/mui/foundation.css"`. A published type source can be imported
with `import type`. The Ziran compiler resolves declarations from `modules/`.
Standalone TypeScript tooling needs its paths mapped to that folder.

## Local module development

Run `ziran link ziran/mui /path/to/ziran/modules/mui` to use an unpublished
checkout locally. Links live in `[links]` in `ziran.local.toml`, and build and
run print each active link. Linking an already locked package preserves its
published lock entry, which `ziran unlink ziran/mui` can use again.

When you run `ziran update`, directly declared `latest` dependencies with an
active link are resolved from their `zx-package.json` and marked as local in
`ziran.lock`. Use this to pick up new dependencies in a linked checkout. For a
package that has yet to be published, declare it as `latest` in `[dependencies]`
and link its checkout to resolve it immediately. `ziran install` rejects locks
with local entries. Before committing a lock, unlink the package and run
`ziran update` against its published version.

## C providers in packages

Linux, Android and web builds resolve C providers from the project lock.
The compiler verifies the provider descriptor and its bundled host files.
Publish reusable app entries and their host providers through the app’s
Gitea namespace. Installed application services use their public app IDs.
For a prebuilt ZX image outside the project, pass `--sdk-from SOURCE` to
locate the original project's lock. The Android wrapper supplies this path
when it builds from application source.

Use `[entries.android]` in `ziran.toml` to select an Android-only service
descriptor from an installed dependency. The path starts with `owner/package`.
The compiler verifies the descriptor and its sources against the package lock.
Other targets leave this service unavailable.

```toml
[entries.android]
"alarms" = "ziran/host/alarms/service.json"
```

Android C providers can declare NDK system libraries by name in the `android`
block of a native or service descriptor. For example, `"libraries": ["z"]`
links `libz.so` for each selected ABI. Providers with a nested `load` block
can declare `libraries` there. Dependency names for `pkg-config` go in
`packages`. Windows providers declare `libraries` the same way. They name the
folders of prebuilt libraries in `includePaths` and `libraryPaths`, extra
executable link flags in `linkFlags` and a provider that opens its own window
with `windowed`; see
[Windows compiler hosts](windows.md#prebuilt-c-libraries).

A module whose C provider calls the HTML document itself, such as
`html_document_parse`, says so with `"html": true` in its `service.json`. The
Linux runner then loads the document before the provider.

## Native SQLite extensions

An app may load SQLite extensions, which are native code, when its `ziran.toml` says so:

```toml
[app]
native_extensions = "sqlite"
```

The image keeps the setting. It is off by default, and a package that the app uses
cannot turn it on. `sqlite` is the only value. An extension runs outside the memory
safety of ZX and fits one operating system and processor; see
[the SQLite module](../modules/sqlite/README.md#native-extensions).

## App-owned host services

An app that provides its own host service declares it under `[services]`.
Each entry names the service and the provider folder inside the project that
holds its `service.json`, in the same descriptor format as a module provider:

```toml
[services]
dew-host = "host/dew-host"
```

The compiler checks every declaration when it reads the project: a provider
folder outside the project or without `service.json` is an error. An app
provider and a package provider cannot supply the same service. Provider
sources can include headers from installed packages by owner and name, such
as `"ziran/host/services.h"`.

Browser providers receive a host with `portable(name)`, which returns a callable
for one uniquely named function exported by the linked ZX program. Resolve it
during preparation and call it while handling requests. The function runs in the
active JavaScript or C executor and shares the program's module state. Missing,
ambiguous and non-callable exports fail explicitly. This lets a browser provider
reuse portable C validation without a native binding or a JavaScript copy.

A package with `hosts.service` pointing to a `service.json` containing only
`{ "external": true }` declares an external service. Use this when the app's
`[services]`, another package's provider, or the embedding supplies the
named service. The build leaves the service unbound when no provider is
linked, and a call returns `undefined` when the runtime has no binding.
Without an external contract, locked builds require a provider. An external
contract can coexist with a provider and omits `hosts.link_service`.

For a service that intentionally runs only on native platforms, declare
`"web": null`. The browser leaves that service unavailable to the app.
An app-owned Android-only service can also declare `"native": null` to leave
it unavailable on Linux.

A JavaScript `web` provider can list native module names in `webNatives`.
The browser build resolves them through the project's native package providers
and links their WebAssembly code. While handling a request, the provider can
look up a registered function with `host.native(name)`, using the `host`
argument passed to its `prepare` function.

A `web` provider can instead be C that runs in the app's WebAssembly:
`"web": {"sources": [...], "adapter": "adapter.js", "register": "name"}`.
This object can also declare `"packages": ["openssl"]` for libraries needed by
its C sources. The build merges these Emscripten ports with the app's native
libraries; the service does not need a native module shim to supply them.
A C `webExecutor` descriptor accepts the same optional `packages` array.
A C `web` provider can also list `files`. Each record supplies a `source`
relative to the descriptor and a `path` under `/ziran/<module>/` in the
browser filesystem. The package keeps these files in its host bundle.
The compiler checks the paths and passes the files to the WebAssembly build.
If the provider answers some requests later while the program waits in the middle
of a call, it lists their names in `waits`, as they are written in the request.
Only a program with one of these names in a text gets the engine that can wait so,
which is about 110 KB larger. All other requests have to be answered at once.

The browser build compiles the sources with the app's native module and
links the adapter as an Emscripten JavaScript library for the browser calls
the C makes. The `register` function runs when natives register and calls
`zx_web_register_service(name, call, dispose, state)` from
`platform/web/service.h`. `call` receives the request's length, or a
negative length when the request is not a string, and reads only the UTF-16
units it needs with `zx_web_request_units`. Text it keeps, such as document
contents, stays a JavaScript string held by handle: `zx_web_text_slice` and
`zx_web_text_parse` make handles from parts of the request without copying
them into WebAssembly, and the adapter reads and creates handles with
`Module.zxTextGet` and `Module.zxTextNew`. Every handle is released with
`zx_web_text_release`, and the table refuses to grow past about a million
live handles. A reply is either units the service owns until its next call,
returned with their length, or a list of handle parts set with
`zx_web_reply_texts`, each raw, JSON-quoted or a number. `dispose`, when it is
not `NULL`, runs once, when the app disposes the service or the page unloads.

## Build entries

`[entries]` names the programs a project builds. Each key is an output name,
each value a source path inside the project. `ziran build PROJECT_FOLDER`
builds every entry into the project's flat `build/` folder. The default output
is `NAME.zx`. The native target writes `NAME`, and the web target writes
`NAME.html` and its accompanying assets in the same folder.

```toml
[entries]
workbook = "src/app.tsx"
cell = "src/cell.ts"
```

Keys in `ziran.toml` tables may be bare (letters, digits, `_` and `-`) or
quoted; package names contain `/` and stay quoted.

## Editor previews

Build a single source entry with `--overlay-stdin` to preview unsaved buffers.
For `--target zx` and `--target web`, stdin is a JSON object mapping absolute
paths of existing files to their replacement text. Imports, includes, resource
paths and diagnostics still refer to the original files. The compiler leaves
them untouched. During live edits, `ziran encode SOURCE --overlay-stdin`
accepts the same input and writes the portable ZX image directly to stdout.
It skips generating declaration files and intermediate image files.

`ZIRAN_WEB_PREVIEW=1` enables live updates in an editor web build. The preview
can replace Lua entry callbacks in the running game or load a new ZX image in
the same page. Mounted views reuse their DOM and matching scalar signals with
unchanged initial values. Changing a game dependency or configuration starts
a new game instance. Changes to host bindings require a new web build. Leave
the variable unset for distribution builds.

## Pages with a Content-Security-Policy

Every web build needs WebAssembly, because the reader of `.zx` images is made of
it. If the page's server sends a Content-Security-Policy, its `script-src` needs
`'wasm-unsafe-eval'`. Without it the page shows a message that says so.

## Web builds translate while they run

An engine that runs a program in the browser contains a small translator. The
program starts in the interpreter at once, and its busy functions and loops become
WebAssembly while it runs. The same happens to a downloaded `.zx` image in the
web runner. Only programs that use the page itself, through `document`, still run
in the TypeScript runner, which is not translated.

Functions are translated between pictures, for about 2 ms at a time, and the
browser compiles them beside the page. A function that would take more than 4 ms
waits until the page is idle. Only a computation that has held up the page for
50 ms gets its translation at once, except in Chrome before version 115, which
compiles too little at once for that. After 500 modules or 32 MB of code the rest
stays interpreted.

A page can set `globalThis.zxLiveCode` before the program starts, to look for a
mistake: `"off"` leaves everything interpreted, `"now"` translates each function as
soon as it is busy, and `"all"` translates every function first. `npm run
check:live-code` compares these ways to run in Node, with random programs too, and
`tests/zx-image/live_browsers.py` compares them in a page of Chromium, Firefox,
WebKitGTK or Chrome on an attached phone. `npm run check:web-files` builds every test
program for the web and compares what its page prints in Chromium with the native
program; `tests/zx-image/web_files.txt` lists those that differ, with the reason.

## Installed application services on Linux

`tools/install-app <application-directory> [artifact.zx]` publishes one numbered
revision into the local application registry. The `[app]` table in `ziran.toml`
identifies the app, API, sequence and entry source. Consumers use
`requestInstalledApp` from `modules/app/installed.ts` to resolve that revision at
each call. See the [app module](../modules/app/README.md) for the protocol.

For `ui = true`, the installer builds the native UI from the same checked
image and records the executable digest. `tools/open-app <id>` opens that
revision. A UI without a service export or advertised capabilities records
`ui_service: false` and opens without a request listener. An app advertising
capabilities must still export its service.

Linux UI packages carry `ziran-app-id` and the PNG from `[package].icon` or
`assets/icon.png` next to the renderer. Keep those files with `ziran-ui`.
To follow the Linux icon theme, declare a freedesktop icon name in the manifest.

```toml
[desktop]
icon = "system-file-manager"
```

This desktop setting takes precedence over the packaged image. It needs GTK 3
and PyGObject. Set `ZIRAN_ICON_THEME` to select a theme when installing outside
a desktop session. The launcher keeps the icon name so theme changes apply.
Refresh the window artwork with `python3 tools/linux-desktop.py --native /path/to/ziran.toml`
for an existing standalone launcher, or `--native-theme APP_ID ICON_NAME` for
a local executable without a manifest. Missing artwork stops a desktop install
before the active revision changes.

The default registry installer uses Python 3.11 and Pillow to publish seven
hicolor sizes and update matching desktop launchers. It preserves arguments,
localized names and actions. Private registries (`ZIRAN_APPS_ROOT`) and
services leave the desktop alone. To refresh the launchers of an existing
UI, run `python3 tools/linux-desktop.py /path/to/ziran.toml`.

### One window for each app

On Linux, an app has one window for each display and data folder. Starting the app
again does one of these:

- The same build shows the window that is already open.
- A newer build takes over its place, size and state. The old program ends once the new
  window shows. If the new one ends before that, the old one goes on.
- An app that keeps no state closes as with its close button. If its `onCloseRequest`
  returns false, both windows stay.

`ziran run`, an installed app and a native build of the same `[app].id` count as one app.
A native build without an ID is known by its file. Another source file of the
project than `[app].source` is a program of its own. Add `severalWindows` to the `<window>`
of a terminal, a file manager or an editor. `ZIRAN_SEVERAL_WINDOWS=1` turns this off for
one start.

Give the state as plain JSON data, and read it before the first view:

```tsx
const handOver = native("window.handOver") as (save: () => unknown) => boolean;
const handedOver = native("window.handedOver") as () => unknown;

const old = handedOver(); // undefined in an ordinary start
handOver(() => ({ page: page.value, seconds: seconds.value }));
```

Starting an app with arguments always reaches the program: an app with a state passes it
on to the new start, and any other app opens another window. Both functions do nothing on
other systems.

The X11 renderer also serves XWayland. An explicit `windowClass` takes
priority over `ZIRAN_DESKTOP_ID`, the registry ID, the packaged ID and the
executable name. Match `StartupWMClass` to that value. A standalone native
binary can use a matching PNG under `icons/hicolor/512x512/apps` in the
user data directory. Set `ZIRAN_DESKTOP_ICON` to an absolute PNG path to
override the packaged artwork for a shared runner. Run `python3 tools/linux-desktop.py --mascot` to refresh
the ZX runner and `.zx` file association icons. This also reconnects a retired
bootstrap launcher to the current SDK if its original executable is missing.

For an older SDL executable whose window lacks an icon, verify that both
`WM_CLASS` fields match its executable name. Run `make build/ziran-sdl-icon`
with the X11 and GDK 3 development libraries installed. Then run
`python3 tools/linux-desktop.py --legacy-sdl APP_ID` for that installation.
This updates a matching `X-Kryon-Installed` launcher and leaves the original
executable in place. On launch, the helper checks the new process ID and
class before filling a missing X11 icon. It exits after the match or ten
seconds. Existing windows keep their current state.

For a UI with a service, requests go to the running process while its window is open. A
background request to a closed window starts the same installed executable
without a display. That invocation reserves the same per-revision socket
address until its runtime closes, which serializes service activation for
that revision. The runtime verifies the provider's identity and finishes
accepted storage writes before releasing the address. Calls that require a
foreground window use the live UI.

When an app needs its own native host services, the same manifest can select a
prebuilt `service` executable with a path relative to the application directory.
The installer stages the portable image and the Linux ELF in the same revision
and records both SHA-256 digests. A change to either artifact requires a new
sequence. Consumers verify the recorded digests and query the executable with
`api` before forwarding a request. Only the owning app supplies the executable.

The executable runs as the current user and inherits the current environment.
It reads a single UTF-8 request from stdin to EOF and writes one UTF-8 reply to
stdout, optionally followed by a final newline. `api` returns a JSON object with
the installed `id` and integer `api`. Use stderr for diagnostics. Requests and
replies are limited to 1 MiB and each invocation has a 15-second deadline.

### Browser application files

Set `ZIRAN_WEB_ASSETS` to an explicit staging directory when building a web
application with native providers. Its contents are packaged at `/app`, the
LÖVE source directory, and loaded before the program starts. Only files placed
in that directory are included; build a public asset set there rather than
pointing at a development checkout. Keep the generated `.data` file or the
[prepared engine](distribution.md#application-files-in-fixed-builds) build’s
`NAME-assets.bin` alongside the HTML, JavaScript, Wasm and ZX outputs. Native provider resources remain in
`/ziran` and cannot be replaced by this application package.

```sh
ZIRAN_WEB_ASSETS=/absolute/path/to/staged-assets ./ziran build game/main.lua --target web -o build/game
```
