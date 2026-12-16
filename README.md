# Ziran

Ziran is a portable application platform written in C. Its compiler turns
JavaScript, TypeScript/TSX, Lua, C, [Python](docs/python.md) and a [Java subset](docs/java.md) into
[ZX03](plans/zx03/image.md) images that
run in the browser and on native hosts. The long-term goal is a portable
operating system inspired by Inferno and Limbo. See the [vision](docs/vision.md).

<img src="docs/ziran-architecture.svg" width="840" alt="Language frontends link a ZX program for direct execution or translation to native code through zx2c">

The compiler and linker produce one ZX program. `ziran run` executes it on a
ZX runner. `ziran build --target native` translates its instructions to C and
invokes the target C compiler. Both paths use the same module interfaces and
ZX runtime. See [architecture](docs/architecture.md) and
[packaging](docs/packaging.md). The [ZX03 specification](plans/zx03/README.md)
describes the portable image and its execution tiers.

Source builds apply the shared [ZX04 optimizations](plans/zx04/README.md)
before writing that image. These include repeated expression reuse, integer
range analysis and [private numeric call inlining](plans/zx04/inline.md).
They run by default. Rebuild from source to pick them up. Opening an existing
`.zx` preserves its saved instructions.

## Build and run

Needs a C11 compiler, Make, Python 3 and `ar`.

    make
    ./ziran check examples/greetings/main.ts
    ./ziran run examples/greetings/main.ts
    ./ziran build examples/greetings/main.ts -o build/greetings.zx
    ./ziran run build/greetings.zx
    ./ziran build build/greetings.zx --target native -o build/greetings
    build/greetings

Run `make install-cli` to install `ziran`, `zx` and `zx2c` in `~/.local/bin`.
The first two commands use this checkout. The standalone `zx2c` binary reads a
complete ZX image and writes C without opening the original sources. To inspect
that step, run `make zx2c` and `build/zx2c build/greetings.zx > /tmp/greetings.c`.
See [native compilation](docs/architecture.md#native-compilation) for linking
requirements and embedding options.

`ziran .` is shorthand for `ziran run .`.
`ziran run`, `zx run .` and `zx run path/to/app`
select the project's `[package] entry`, `[app] source` or a named `[entries]`
source (directory name, `main` or the only entry). Pass arguments with `zx run -- args`.

For LÖVE development, run `make install-cli native-host` with the native
libraries installed. This builds `build/ziran-native.pack` alongside the SDK.
`run` and `package` load matching libraries directly from this archive when
the user cache is empty, without starting Python or a C compiler.
Each game still compiles its own ZX image. A provider with changed inputs
builds from source. Run `make native-host` to refresh the SDK archive.

Without a declared entry, `run` looks for `main`, `app`, then `index` in the
project root and `src/` for each name. It recognizes Lua, C, TypeScript, TSX,
JavaScript, Python, Java and HTML. If two extensions match, specify the source explicitly.
When `ziran.toml` is missing, running a directory creates an `[entries]` table
for the discovered file. Running a file directly leaves the project unchanged.

A Lua build writes only the `name.zx` image. A TypeScript library build also
writes a `.zx.d.ts` interface.

    ./ziran build examples/greetings/functions.ts -o build/functions.zx
    ./ziran inspect build/functions.zx

VS Code Play shares the browser host between previews with matching providers
and tools. Run `make preview-host` with the web SDK installed to create
`build/ziran-preview.pack`. The first preview can then use the optimized LÖVE
WebAssembly host even with an empty user cache. Browser-only changes rebuild
JavaScript while reusing WebAssembly when the provider configuration, native
sources, included headers and toolchain still match. Without a matching native
host, Play builds one with optimizations disabled to shorten compilation.
Each preview build compiles the project's own ZX image.

## Runners

| Build | Output in `build/` | Host |
| --- | --- | --- |
| `make runner` | `ziran-run` + `zx-*.so` | Linux console, libraries and X11 views |
| `make runner-core` | `zx-core` | POSIX console and library host, no display |
| `make runner-portable` | `libzx.a` | C11 interpreter and launch API for custom hosts |
| `make runner-windows` | `ziran-run.exe` | Windows x64, cross-built with MinGW |
| `make runner-web` | `zx-runner.html` + host files | Serve over HTTP; `zx-runner.html?image=greetings.zx` |
| `make runner-android` | `zx-runner.apk` | Android document picker, console and Canvas views |

`--exports` lists a library's public names; `--call twice '[21]' image.zx`
calls an export with JSON arguments. Provider profiles select services at
build time (`RUNNER_PROFILE=path/to/app.zx`); runners execute program code
with the capabilities of the selected host.

## Packages and apps

    ./ziran build examples/counter.tsx -o build/counter.zx
    ./ziran build examples/counter.tsx --target web -o build/counter-web
    ./android/build.sh build examples/counter.tsx

Examples that use packages ship `ziran.toml` + `ziran.lock`; run
`ziran install` there before `npm run check`, `ziran update` to refresh the
lock. Module repositories are pinned under `modules/` — see
[module boundaries](modules/repositories.md) and
[application ownership](docs/vision.md). For API ports, see the
[C99 module and coverage guide](modules/compatibility.md) for design decisions,
verification steps and example agent prompts.

## Serve a project locally

    ./ziran server public
    ./ziran server examples/counter.tsx --port 4180
    ./ziran server build/site.zx

Open `http://127.0.0.1:4173/` for the default port. Omit the path to use the
current directory. Pass an explicit entry file if the directory has several
entries. The server requires Python 3.11 or newer and the dependencies of the
Ziran web target. It serves only the temporary web build on loopback.

Saving a source file rebuilds the project. Linked CSS changes update in place
on HTML sites. Other changes reload the page. Compiler errors appear in the
browser and clear on the next successful build. Press Ctrl+C to stop.

For a local API, pass `--api path/to/handler.py`. The module exports
`handle(method, path, body)` and returns `(status, result)`. The server strips
`/api` from the path and decodes the JSON body before calling the handler.
It passes `application/octet-stream` uploads as bytes (up to 50 MiB). Return
bytes for a binary download or a generator for server-sent events. Each yield
sends one JSON event. Yield `None` for a keepalive comment. Editing the API
or a local Python helper reloads the handler without reloading the page.

## Round-trip a website through ZX

    ./ziran build public/index.html -o build/site.zx
    ./ziran build build/site.zx --target web -o exported/index

Serve `exported/` as the web root. The first command uses the directory of
`index.html` as the source root. It collects linked local pages, stylesheets,
fonts, media and web manifest assets. It compiles local JavaScript files,
inline scripts and HTML event handlers to ZX functions with the same compiler
and linker used for TypeScript. The image contains the linked modules and
public files, so the second command works without the source tree.

The web target writes HTML and assets at their public URLs. It reserves
`/_zx/` for the browser runtime, compiled code and script entry points. The
browser schedules the script tags and supplies the DOM. The ZX runtime runs
page code, shares classic globals within a document and evaluates each module
once. The native view renders the static layout. Use a separate output folder
so the build can manage its own files.

Local `.js` and `.mjs` modules can import each other in a cycle. Functions
are available before evaluation, and reading a lexical binding before its
declaration runs raises `ReferenceError`. Static namespace imports and
`import()` share live exports in the browser.

A `.js` or `.jsx` entry can use JSX and import the same modules as a TSX
entry. The live examples for [React](https://ziran-lang.org/examples/react),
[Material UI](https://ziran-lang.org/mui) and the other frameworks include a
JavaScript source next to TypeScript, Lua and C.

The compiler packages local `import()` targets as ZX. For example,
`` import(`./locales/${language}.js`) `` selects matching files under
`locales/` at build time and evaluates the requested module on first use.
A fully computed path such as `import(userSelection)` can include every
`.js` and `.mjs` module under the public root. Keep private code and build
outputs outside that root. Discovery skips hidden entries, symlinks,
`node_modules`, `/_zx/` and classic script tags. A computed URL outside the
packaged modules rejects with `TypeError`. Remote scripts and runtime source
compilation are unsupported.

Server routes, external services and assets addressed only by computed URLs
remain the site's responsibility. Rebuild earlier website images from HTML
to compile their scripts. A standalone `.js` entry can also be built to ZX
and exported with `--target web` for use in an existing document.

The [JavaScript coverage report](https://ziran-lang.org/coverage/javascript)
shows a sample of Test262 cases across the ZX interpreter, native executables
and the portable interpreter. See
[how the sample is selected](tests/coverage/README.md#javascript--test262).

## Modules and apps

- [Modules](modules/README.md) — JSON, byte codecs, hashing, authenticated
  encryption, storage, calendar/time, i18n, [icons](modules/icons/README.md),
  [HTTP](modules/http/README.md), MUI, [love](modules/love/README.md)
  (LÖVE 11 in C), terminal, desktop.
- [Habits](https://git.waozi.xyz/waozi/habits) — original v1 records on ZX;
  account sync migration remains. Check with `npm run check:habits`.
- [Python](docs/python.md) — compile `.py` files to ZX with CPython 3.13 at build
  time. Run `npm run coverage:python` to reproduce the [syntax coverage report](https://ziran-lang.org/coverage/python).
- [Java](docs/java.md) — experimental source frontend targeting ZX. Try
  `./ziran run examples/gdx/Catch.java` without installing a JVM.
- [libGDX](docs/libgdx.md) — portable API bindings shared by all frontends.
  Play `./ziran run examples/gdx/main.tsx` or run `npm run coverage:libgdx`
  to compare the math API and game simulation with upstream.
- [Lua](docs/lua.md) — Lua 5.1 sources compile to the same ZX images and
  import TypeScript modules.

[Standards coverage](https://ziran-lang.org/coverage) includes separate reports
for [Java language examples](https://ziran-lang.org/coverage/java) and the
[libGDX core API](https://ziran-lang.org/coverage/libgdx). Reproduce them with
`npm run coverage:java` and `npm run coverage:libgdx`. The [coverage guide](tests/coverage/README.md)
explains how to read the results and run all suites.

## Source layout

| Path | Owns |
| --- | --- |
| `src/compiler/` | Language frontends, type checker, linker and instruction lowering |
| `src/zx2c/` | Standalone image translator, native host startup and feature analysis |
| `src/zx/` | ZX format, tagged values, loading, execution |
| `src/platform/` | native and browser hosts |
| `src/ui/` | layout, CSS engine, text editing, accessibility |
| `tools/` | package publishing, app install, browser builds, audits |
| `examples/` | runnable multi-file examples |
| `modules/` | pinned generic SDK modules |
