# Web development

## Serve a project locally

    ./ziran server public
    ./ziran server examples/counter/main.tsx --port 4180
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

Programs run in the ZX engine as WebAssembly. Only programs that use the page itself,
through `document`, run in the browser runner. A release brings finished engines, so
most builds need no C compiler. Programs that use C modules with native code also need
[Emscripten](https://emscripten.org/) for the web target; the build says so if it is
missing.

The build leaves out of the engine what the program can never reach, so a small program
is a small download. The build stops and names the function if something that is left
still leads to one that is not. If a page ever stops with "this engine was made without
part ..." or "without function ...", that is a fault of the build; please report it.
Pages that open other `.zx` files, such as the runner page, keep the whole engine. A
build with `ZIRAN_WEB_NAMES=1` keeps the names of the engine's functions for a profile.

What a program prints appears in the browser's console. The page itself shows why a
program stopped: an error that nothing catches, or after `os.exit(3)`, `sys.exit(3)`,
`process.exit(3)` or C's `exit(3)` what it wrote to its error output. A program that ends
itself runs no more timers, and with status 0 its page stays as it is.

## Compile a fixed application ahead of time

    ZIRAN_WEB_AOT=1 ./ziran build examples/counter/main.tsx --target web -o build/counter

This option requires Emscripten. The build emits LLVM for every function in the
linked ZX image, including module initializers. It links those functions and the
C engine into one size-optimized WebAssembly module and omits the
live translator. Keep the generated JavaScript, Wasm and ZX files together.
The browser checks the image against the hash embedded in its loader.

Use this for a fixed C engine build. Dynamic runners, editor previews, resumable
calls without host suspension and selective native profiles are incompatible.
The complete module can increase download size and compilation time. Compare
startup and steady frame times on the target device before enabling it for an app.

## Build a game that never waits

    ZIRAN_WEB_WAITS=0 ./ziran build game/main.lua --target web -o build/game

Some calls of LÖVE wait for the browser, such as `love.timer.sleep`, a message box or
the clipboard. To stop inside such a call, the whole engine is built with Asyncify,
which makes it much slower and larger. A game that uses none of them can do without:
with `ZIRAN_WEB_WAITS=0` its engine is about a third smaller, and its frames take about
a third less time on a slow phone.

- The page loads the save folder before the game starts.
- `love.filesystem.flush()` starts to store the changes and returns at once. It returns
  false when the browser refused the changes before, so call it again a little later to
  learn whether the last ones were stored.
- WebP pictures of `love/ui` appear when the browser has decoded them.
- Coroutines and calls that have to wait stop the program with an error that names the
  call. Persistent `ziran/files` libraries do not open.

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

The compiler packages local `import()` targets as ZX. The expression
``import(`./locales/${language}.js`)`` selects matching files under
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
[how the sample is selected](../tests/coverage/README.md#javascript--test262).
