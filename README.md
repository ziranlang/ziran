# Ziran

Ziran is a general-purpose language and runtime with an optional UI. The
compiler, ZX execution engine and native UI are implemented in C in this repository. The
current build and application pipeline do not invoke the legacy Ziran compiler
or Kryon. `ziran` remains the command-line executable name; TypeScript and TSX
are the application and module source languages.

The long-term goal is a portable operating system inspired by Inferno and
Limbo, with ZX files as the common executable format for applications, services
and modules, and post-quantum cryptography as part of the architecture. See the
[vision](docs/vision.md) for the direction and current implementation boundary.

Ziran compiles TypeScript and TSX into portable `.zx` modules and native
executables. Modules run independently of the UI. The native target generates
C functions and uses the system C compiler; the executable needs neither Node
nor a JavaScript engine.

The checked module pipeline supports styled TSX, text input, persistent records,
JSON and an Android host. Application metadata, scene-specific hooks and Debian
packaging are still being migrated. See [architecture](docs/architecture.md) for
the exact boundaries.

The optional [icons module](modules/icons/README.md) contains all 62 Kryon UI
icons. Profile pictures belong to the separate Entity app in `apps/waozi/entity`.
PNG, WebP and AVIF imports are binary ZX resources, carried through module linking and
native builds. Native UI programs that use images link the
separate PNG/WebP renderer, and the [avif module](modules/avif/README.md) when
they contain AVIF; the execution core has no image or Cairo dependency.

Reusable SDK modules are independent repositories pinned under `modules/` as
Git submodules. Initialize them with `git submodule update --init --recursive -- modules`.
See [module repository boundaries](modules/repositories.md) and the
[application hierarchy](apps/README.md).
The independent Lumi app in `apps/waozi/lumi` supplies reusable guided onboarding;
Habits embeds its controller and view while keeping app-specific steps and data.

## Build and run

ZX and native builds require a C11 compiler, Make, Python 3 and `ar`.
The launcher recompiles changed compiler sources and their dependents into
one cached library. `make clean` removes the library and the project build.

    make
    ./ziran check examples/greetings/main.ts
    ./ziran run examples/greetings/main.ts
    ./ziran build examples/greetings/main.ts -o build/greetings.zx
    ./ziran build build/greetings.zx --target native -o build/greetings
    build/greetings

A library builds the same way and includes a `.zx.d.ts` interface:

    ./ziran build examples/greetings/functions.ts -o build/functions.zx
    ./ziran inspect build/functions.zx

Sources can import that compiled image directly. The C embedding API is in
[src/zx/runtime.h](src/zx/runtime.h).

Inspect the native document tree built from a UTF-8 HTML file or standard input.

    ./ziran inspect-html site/cockpit.html

The command emits JSON with element names, attributes, text, comments and
processing instructions. It runs with scripting disabled. The
[HTML coverage suite](tests/coverage/README.md) lists the parser behavior
currently exercised and the areas that still need implementation.

Command-line tools, batch jobs, services and libraries can run without a UI.
Programs without a view use the headless runtime; their native builds omit the
windowing and rendering code and do not need a display server. Host providers
are linked when requested by the program, so a headless tool can use a C module
without importing the UI. A library has neither an application entry point nor
a view and runs when its exports are called.

The greetings example above is headless. Its ZX image also runs directly:

    ./ziran run build/greetings.zx

For generated-function reachability, build with `ZIRAN_NATIVE_COUNTS=1` and
`--target native`, then run with `ZIRAN_NATIVE_COUNTS_FILE` set to an output path.
The process writes a TSV at normal exit containing the full ZX image SHA-256 and
every function's entry count, including zero counts. `emit-native` output supports
the same mode when compiled with `-DZIRAN_NATIVE_COUNTS`. Ordinary builds omit the
counters. Instrumented runs measure reachability; use ordinary builds for timing.
Forced process termination does not write a profile, and an unobserved function
may still be needed by another scenario.

Set `ZIRAN_NATIVE_PROFILE` to the counts TSV when building a native executable
or Android APK. Functions with nonzero counts compile to native code, and the
remaining functions run as bytecode. The profile must match the whole ZX image,
including its resources. Collect new counts after changing the image. Counting
builds require all functions to be native.

## Counters

The existing `examples/two-counters/` folder contains the counter component and
its entry points. Run `ziran install` in that folder once, then build the checked
module example for native UI or the browser:

    ./ziran run examples/two-counters/main.tsx
    ./ziran build examples/two-counters/main.tsx --target native -o build/counters
    ./ziran build examples/two-counters/main.tsx --target web -o build/counters

Native UI needs X11, Xft, XRender, Fontconfig, Pango/Cairo and SQLite development files. Serve web output over
HTTP, opening `build/counters.html` for this example. Web `-o` names a file
stem: the build writes `counters.html`, `counters.js`, optional `counters.wasm`
and `counters-*` resources into the same flat folder. Other entries in the
folder remain intact. Native and web intermediates use the owning project's
external cache and are removed after success. `ziran clean [DIRECTORY]` removes
that project's `build/` and cache. `BUILD_DIR` selects the root tool output
folder, including tools built by the launcher.

Browser host packaging uses Node 22.18+ and `npm ci`; the deployed browser
app needs no Node installation.

See the [supported TypeScript subset](docs/typescript.md) before porting an app.
Unsupported syntax fails with a source location.

## Lua

Lua 5.1 sources (with LuaJIT's `goto` and `bit`) compile to the same ZX
modules, and Lua and TypeScript modules import each other. The
[love module](modules/love/README.md) implements the LÖVE 11 game API in C:

    ./ziran run game/main.lua

See [Lua sources](docs/lua.md) for what is supported.

## Habits

`apps/waozi/habits/` has separate overview, details, editor, day-entry, shop and guide screens, a language dropdown, record storage and 109 exposed translation catalogs.
Catalog lookup uses the [shared i18n module](modules/i18n/README.md).
Its profile screen comes from the separate [Entity app](apps/waozi/entity/README.md),
which also has its own runnable entry point and independent Git history.

    npm run check:habits
    ./run-habits.sh
    sh apps/waozi/habits/android/build.sh build

Run the launcher from the Ziran folder. The `./ziran` command uses
`tools/native-env` to expose the configured `SQLITE_HOME` and installed Nix
networking development metadata to `pkg-config` alongside system packages.

Habits is pinned as a Git submodule with its original history. Its own strict
TypeScript project supplies editor diagnostics.
The port now uses the original v1 records, canonical commit receipts and revision
checks in an atomic local document. It imports the early scalar prototype once;
optional account storage now stages complete downloads and reconciles incoming
records atomically. Optional record encryption and v6 exchange-body codecs use
the original wire format. Account database migration, login and authenticated
transport are still being ported.
Standalone initialization is separate from the optional `apps/waozi/habits/embedded.tsx`
entry, which connects the original records/account/events/links/sync endpoints.
See [Habits embedding](apps/waozi/habits/README.md) for its provider contract and remaining work.
Language selection is saved with app data. Native text needs fonts covering the
selected language, such as Noto Sans CJK.

Reusable JSON, byte codecs, hashing, authenticated encryption, document storage,
calendar/time, bounded formulas and text
helpers live in [modules](modules/README.md); they have no UI dependency.
The optional [HTTP module](modules/http/README.md) supplies native, Android and
browser transports. Providers and networking dependencies enter target builds
only when a linked image binds the service.

The original app is the feature and behavior reference. Full parity, including
account sync, is required before claiming a performance win; see the app's
[parity requirements](apps/waozi/habits/README.md). Version-to-version Habits benchmarks are private local measurements.

Opt-in [standards coverage suites](tests/coverage/README.md) measure HTML Living
Standard, current CSS and TypeScript behavior separately. Run `npm run coverage`
to see passing, failing and untested features; they do not run during ordinary
checks or builds. Full standards conformance is still incomplete.

## Source layout

- `src/compiler/` — checked TypeScript frontend and native C generation
- `src/zx/` — portable format, tagged values, module loading and execution
- `src/platform/` — native and browser hosts
- `src/ui/layout/`, `src/accessibility.c` — shared scene layout and accessibility
- `tools/` — package publishing, app installation, browser builds and audits
- `examples/<name>/` — all sources for a multi-file example
- `modules/` — generic libraries, components, protocols and optional host providers
- `apps/waozi/` — Waozi products: Dew, Entity, Habits and Lumi, each with its own scope
- `apps/README.md` — application grouping and ownership conventions
- `types/`, `docs/` — API declarations and documentation
- `build/` — ignored generated headers, C, JavaScript, images and executables

The compiler is written in C, including parsing, type checking, module linking,
ZX encoding and native C generation. Node and TypeScript are optional tools for
packaging the browser host and running reference coverage checks. Generated
JavaScript and headers belong in ignored build output.

## Build packages and apps

Build a portable ZX image from source, then use the same image or rebuild from
source for the target platform.

    ./ziran build examples/counter.tsx -o build/counter.zx
    ./ziran run build/counter.zx
    ./ziran build examples/counter.tsx --target web -o build/counter-web
    ./android/build.sh build examples/counter.tsx

The examples that use Ziran packages (`i18n`, `icons`, `mui`, `three` and
`two-counters`) are projects with their own `ziran.toml`, `ziran.lock` and
ignored `modules/`. Run `ziran install` in each of those folders before
`npm run check`, and `ziran update` there to refresh a lock. `host.tsx` in
`two-counters` uses the published `ziran/counter` package; `main.tsx` uses the
local counter component.

See the [TypeScript reference](docs/typescript.md), [ZX image format](docs/bundle.md)
and [packaging instructions](docs/packaging.md). `make android` builds the checked
counter example for Android. Installation and releases are separate actions.
