# Ziran website

## Deployment

Production at https://ziran-lang.org/ is published only by the **Publish website**
GitHub Actions workflow in `.github/workflows/site.yml`. Push completed, locally
validated changes to `master`; CI builds the playground, verifies the target
matrix and site links, and uploads the site to Cloudflare Pages.

To redeploy the committed `master` revision, run
`gh workflow run site.yml --ref master`. Never invoke Wrangler directly on the
local machine. Cloudflare deployment credentials belong in the workflow's
`CLOUDFLARE_API_TOKEN` and `CLOUDFLARE_ACCOUNT_ID` repository secrets.

## Target matrix

`targets.html` contains the current generated measurements and methodology.
Its generation and verification belong to the benchmark lane.

## Browser playground

The homepage editor runs the repository's actual module loader, checker,
ZX linker and Wasm tier in a Web Worker. Its runtime loads only when someone
presses Run. It has the portable subset's language coverage and no installed
host capabilities. Workers can be stopped and are recreated for each run.

## Generated pages

`scripts/site_pages.py` writes every page built from the repositories: the
examples, the module index (`modules.html`), one API page per standard module
(`std/`), one page per public ziranlang package (`packages/`, read from
`../packages`), the guide rendered from `docs/USAGE.md`, `docs/COMPILER_API.md`
and the documents they link to (`guide/`), and `sitemap.xml`. Private package
repositories are left out. Historical baseline comparisons are omitted from
the package reference; release history belongs in each repository’s changelog. A module is marked stable when it ships in the
latest `v*` release; a package, when it has a release tag.

```sh
python3 scripts/site_pages.py --ziran build/bin/ziran
python3 scripts/site_links.py
```

`scripts/site_links.py` checks every local link, asset and `#fragment` offline.
It needs `python3-markdown`.

## Build and preview

Activate Emscripten SDK 6.0.6 and Go 1.27. The publishing workflow uses Go
1.27.4. Run these commands from the repository root.

```sh
make all
build/bin/ziran run --target=c scripts/build_playground.zi
python3 -m http.server 8765 --bind 127.0.0.1 --directory site
```

Open `http://127.0.0.1:8765/`. A web server is needed for the worker and
WebAssembly assets; opening `index.html` as a file still shows the examples.

The runtime assets are generated and ignored by Git. The website workflow
builds them before deploying, including when the compiler or standard library
changes. Local build objects and the Emscripten cache live under `build/`.

The TypeScript example loads `ts2zi-wasm-exec.js` and streams the
gzip-compressed `ts2zi.wasm.gz` when run.
The pinned tsgo checker resolves authored TypeScript and JSX before the
ordinary Ziran compiler verifies ownership and borrowing and runs the
resulting program. Diagnostics use the authored TypeScript file, line, and column.
`tests/playground_runtime.cjs` checks execution and authored diagnostics
against the built runtime. Run it with `node tests/playground_runtime.cjs`.

Editors that provide their own host can write authored `.zi`, `.ts`, and
`.tsx` sources into `runtime.FS` and call the browser runtime.

```js
const status = await runtime.buildBundle(root, search, inputs, entryModule,
  entryFunction, bindings, output, project);
```

Search roots and input files are newline-separated filesystem paths. Named
roots use `name=/directory`. Bindings are newline-separated checked
`caller:capability=provider:function` descriptors, as with `ziran bundle --bind`.
An empty string supplies no bindings. `project` is the optional virtual path
to `tsconfig.json`. Public native TSX functions can provide a capability with
the same signature. Read the compiled `.zx` at `output` after status `0`.
Failed compilation removes the output. Hosts that pass only Ziran source
can also call the synchronous seven-string `BuildBundle` C entry point.

`build/bin/ziran run --target=c scripts/build_playground.zi -- --output-dir DIR --embed-file local@/virtual`
builds the runtime for another site with additional library sources.
Use `--zi2c PATH` and `--build-dir DIR` for a separate compiler build directory.
`node tests/web_bundle_runtime.cjs` checks this compiler API. Native browser
hosts can keep a bundle instance across frames and bound each call with
`BundleInstanceLimitSteps` (`LimitBundleSteps` in `std/bundle_host`). The generic
Web bridge accepts both wasm32 pointers and lowered memory64 pointers.

With Chromium and Xvfb installed, `node tests/playground_browser.mjs` checks
editing, execution, cancellation, diagrams, and responsive layouts. It starts
its own local server and a private display, without using the desktop display.

The browser test needs Node.js 22 or newer (for the built-in WebSocket client).
Set `CHROMIUM=google-chrome` when using Chrome instead of Chromium. It also
checks the main documentation, module, package and guide layouts at six widths
from 320 to 1440 pixels. Captures are written to the ignored
`build/site-verification/` directory; the private browser profile is removed
after the run.
