# Immutable distribution capabilities

Build an application with `ZIRAN_DISTRIBUTION=direct`, `fdroid`, `gplay`, or
`unknown`. Missing identity becomes `unknown`; invalid identities fail the build.
`ZIRAN_WALT_PAY=1` enables the local `waltPay` capability only for `direct`.
Its default is `0`. Neither F-Droid nor Play accepts that capability, even when
the build environment requests it. Android maps `standard` to `direct` and
checks that supplied images match the package identity and capability.

Every application built for an edition (`direct`, `fdroid`, `gplay`) carries one
resource with MIME `application/vnd.ziran.distribution+json`. Builds without an
edition carry none and read as `unknown`. Libraries do not choose distribution.
The portable native service `service("distribution")("state")` returns:

```json
{"version":1,"edition":"direct","waltPay":false}
```

The service reads the loaded image, never the runtime environment or issuer.
Old images report `unknown` with no capability; duplicate descriptors return
undefined. Other operations return undefined. Linux, Android and Windows use
the Host provider; the WebZX C host uses the same C99 descriptor reader.

## Package omission

Keep a connector and all its resources/imports behind a separate package entry:

```json
{
  "entries": {
    "wallet-funding": {
      "source": "profile/walt-funding.tsx",
      "capability": "waltPay",
      "excludedSource": "profile/wallet-funding-disabled.tsx"
    },
    "wallet-funding-disabled": {
      "source": "profile/wallet-funding-disabled.tsx"
    }
  }
}
```

Both entries must expose the same interface. The excluded component is inert
and imports no connector code, provider, branding, handoff or assets. Consumers
import the named package entry, never its enabled source path. Resolution chooses
the excluded entry **before loading** module code. This is deliberate package
omission, independent of runtime UI gates. Publication requires the disabled
source to have its own public entry and writes `excludedFile` referencing that
entry's image. Source and binary lock records retain the capability fields.
Missing excluded fields fail resolution. An unknown capability is unavailable.

This policy does not attest arbitrary third-party HTTP clients. Applications
must also validate an authenticated issuer capability before fetching provider
capabilities, creating an order or opening a handoff. Merchant credentials,
approved product/payer and actual service eligibility remain independent server
activation requirements. Do not enable a merchant based on build identity.

## Validation

`python3 tools/packages/tests/distribution.py` builds real ZX applications,
inspects decoded graphs and executes the native service for unknown, F-Droid,
Play, direct-off and direct-on builds. It changes runtime environment variables
to prove identity remains unchanged, rejects invalid build flags, and checks
installed source, binary and self-package entry omission. It also stages real
public entry images and checks that publication and binary lock metadata retain
the exclusion. `ZIRAN_DISTRIBUTION_TEST_WEB=1` additionally builds a WebZX host
for browser verification. It does not publish, test payment, activate a merchant,
or verify a released APK or device installation.

## HTML websites

For websites without scripts the compiler writes the linked HTML and assets
from the ZX image directly. This requires neither Node nor SDK engine packs.
A renamed entry keeps its original URL. The driver checks all routes before
writing and removes an obsolete file only when its contents match the last
build.

For scripted sites set `ZIRAN_WEB_PREPARE_PROVIDER` to a pack directory on a
source build. The SDK bundles the script image there with the parser runtime.
Set `ZIRAN_WEB_STOCK` to that directory to rebuild offline from HTML or ZX.
Changes to text, styles and other asset contents can reuse the same pack
when the script image, route list and bindings are unchanged. Rebuild the
pack after script changes. The browser still controls classic and module
script scheduling. Check both paths with
`CHROMIUM=/usr/bin/chromium python3 -B tests/zx-image/web_static_site.py`.

To edit scripts offline, prepare `runtime-website.pack` with the `--documents`
command below. Set `ZIRAN_WEB_DOCUMENT=runtime` and point `ZIRAN_WEB_STOCK` at the
pack directory for each HTML build. This mode embeds the script image and
its bindings in `_zx/runtime.js`. During HTML parsing, the browser runs the
scripts synchronously with the ZX interpreter and WebAssembly reader. Even
pages without numeric operations include that reader. The default prepared
script bundle instead includes JavaScript compiled for the selected image.
Run `python3 -B tests/zx-image/web_page_scripts.py` with the same settings
to check modules, event handlers, shared globals and numeric operations.

## Stock web builds without child tools

From the SDK root, run `node --experimental-transform-types tools/web/stock.ts build/web-stock`
to prepare eight engine packs, four engine shells, the standalone runner
and the DOM and HTML runtimes. This SDK production
step uses Node, esbuild and Emscripten. Ship `build/web-stock` alongside the
matching SDK sources or point `ZIRAN_WEB_STOCK` at the pack directory.

For a stock console or view application the compiler checks the selected
packs, their input hashes and ABI, fits the engine and writes the HTML,
JavaScript, provider, Wasm and portable ZX image. A missing or stale selected
pack stops the build. When `ZIRAN_WEB_STOCK` explicitly selects a directory,
a missing document, provider, preview or asset variant also stops the build
before starting Node. An incompatible toolchain override such as `CPATH` or
`EMCC_CFLAGS` also stops an explicit stock build. Prepare the missing variant or set `ZIRAN_WEB_ENGINE=build`
for a source build. Rebuild the packs after changing their inputs.
Applications with unprepared custom providers or compiled units, unpacked DOM pages,
or special build options can still require the script packager. On Linux, `python3 -B tests/zx-image/web_stock.py build/web-stock`
compares outputs against that build, traces process launches and connections,
and exercises the pages in Chromium.

To check an installed SDK from a matching source checkout, run
`python3 -B tests/zx-image/web_launcher.py /path/to/sdk --launcher /path/to/ziran`.
The test starts in an empty project directory with a clean home and empty
PATH. It checks that the launcher executes the expected SDK compiler in the
same process and compares a console edit and view with source builds. Omit
`--launcher` to start the SDK launcher directly. Supply `--packs DIR` only
when testing a separately prepared pack directory.

Set `ZIRAN_WEB_RUNNER=1` to build a standalone picker. The input program
selects providers. The picker loads a guest image at runtime, so its output
omits the input image and keeps the full asynchronous view engine. A DOM
guest that needs no native bindings skips the engine download. For custom
providers, keep `ZIRAN_WEB_RUNNER=1` set during both provider preparation
and offline builds. Prepare staged files as described below. The guest script
checks the archive before mounting it for a native guest.

Run `node tests/zx-image/web_runner.mjs build/web-stock` to compare the
stock picker with a source build and open DOM, console and view images in
Chromium. Replace the directory with `--services` to prepare and test a
custom runner. Append `--assets` to either command to exercise file edits.

For plain DOM pages the standard SDK packs include the reusable shell. To
prepare the DOM and HTML runtimes without a sample app or a C engine, run
`node --experimental-transform-types tools/web/stock.ts build/web-stock --documents`.
Add `--preview` for the editor shell. The generator uses the shipped ZX reader
when its inputs match. Rebuilding a stale reader requires Emscripten. The
pack checks the reader sources and headers when building offline. Verify with
`python3 -B tests/zx-image/web_stock.py build/web-stock --documents`, adding
`--preview` for editor builds.

For an exact DOM bundle or a page with providers, set `ZIRAN_WEB_PREPARE_PROVIDER` to
an absolute pack directory and `ZIRAN_WEB_ENGINE=build` for the source build.
Use `ZIRAN_WEB_STOCK` pointing to that directory on subsequent builds. By default,
the bundle includes JavaScript compiled from that exact image. Prepare it
again after editing. To reuse a pack across compatible edits, set one of
these options on both preparation and subsequent builds.

- `ZIRAN_WEB_DOCUMENT=runtime` builds a standalone page. The browser compiles
  the ZX graph on startup. The driver updates the SHA-256 fetch integrity
  check for each image. The page has no hot reload interface.
- `ZIRAN_WEB_PREVIEW=1` builds an editor preview that accepts image updates.

The shell includes the selected SDK browser
adapters and can load freestanding C services. For services such as storage,
the browser runs the document code and the pack supplies the intact Wasm
service module and its loader. Document services use the same port checks as
console engines. Paint includes its fonts and the Cairo license notice.
Pages importing a native library such as AVIF include its Wasm module, loader
and notices, with or without a separate browser service.
A page that names `onPinch` uses a separate pack with the native gesture
provider, even without a service declaration. Adding or removing that binding
in a document preview requires reloading the page.
For a native import or document service reading files under `/app`, prepare with
`ZIRAN_WEB_PREPARE_ASSETS=1` and supply `ZIRAN_WEB_ASSETS` when consuming
that pack. `python3 -B tests/zx-image/web_document_assets.py` verifies file
edits and archive checksums. Changing the service selection requires its own
pack. A change in native bindings requires reloading the page.
Run `python3 -B tests/zx-image/web_documents.py` and
`python3 -B tests/zx-image/web_provider_c.py` to check document builds.

For editor previews, run the same preparation command with `--preview`.
It adds four engines and two shells to the directory. Each preview engine
retains pattern support and the full code needed by later edits. Set
`ZIRAN_WEB_PREVIEW=1` for a preview build. An explicit `ZIRAN_WEB_STOCK` selection takes
precedence over cached editor hosts. Without it, a current editor host can
serve the preview. Explicit `prepare` builds continue to produce the
separate SDK preview archive. Add `--preview` to the Python check to compare
all four preview combinations.

## Web engines at a release

An offline SDK can include the generated `api/` package tree under
`tools/web/engines/` alongside the matching `tools/web/engines.json`. When
that directory exists, the SDK checks the selected variant’s source hashes
and both compressed files before writing the provider and Wasm module.
Missing, stale or damaged inputs stop the build without a registry request.
Custom C code still requires a source build. `ZIRAN_WEB_ENGINE=build`
explicitly selects the source toolchain.

Without the bundled directory, a web build can download its engines from the package registry
by the fingerprint that `tools/web/engines.json` records. Every change to an
engine source makes that record stale, so master does not renew it; builds from
master compile the engines with Emscripten until the next release. A release is
prepared on its own branch, `release/<version>`, which later pushes to master do
not change. It publishes the engines in this order, before `VERSION` changes:

1. Run `work release ziran/ziran <version>`. It makes the branch and a working
   copy with all pinned modules, `$E`.
2. Build and record the engines from that copy:
   `ZIRAN_ROOT=$E EMCC_JOBS=2 nice -n 15 node --experimental-transform-types tools/web/engines.ts --write $E/build/engines`.
   Run it again with `--build` instead of `--write`; it must match.
3. Commit the record, `tools/web/engines.json`, in the copy.
4. Upload the eight engines from that same run, the files under
   `$E/build/engines/api/packages/ziran/generic/web-engine/<fingerprint>/`,
   to the generic package `web-engine` with the fingerprint as its version.
5. Build one web program from the release commit without Emscripten on `PATH`.
   It has to download the engines; a 404 means step 4 is incomplete.
6. Only then date the changelog section, run `./update_version.sh`, commit and
   run `work push ziran-<version>`. The workflow tests and tags the newest commit
   of the branch, so a fix only needs another push. When the tag exists,
   `work land ziran-<version>` merges the branch into master.

   The release stops if a source of the engines has
   changed since or an engine is not published, which
   `python3 scripts/check_web_engines.py` also tells before.

### Engines with native providers

Prepare the stock shells first. For a fixed application with SDK native
providers, set `ZIRAN_WEB_PREPARE_PROVIDER` to the same absolute pack directory
for one source build. The build also saves the uncut engine. Later builds with
`ZIRAN_WEB_STOCK` can fit that engine to other ZX images and edits that use the
same registration order, native paths, features, scheduler and pattern support.
A changed provider selection needs a new pack. Each selected pack verifies the
SDK files it used. Engines that embed time zones also check the database index
and included files under `/usr/share/zoneinfo`.

```sh
packs="$PWD/build/web-stock"
ZIRAN_WEB_PREPARE_PROVIDER="$packs" ZIRAN_WEB_ENGINE=build ./ziran build tests/coverage/python/programs/loop_sendfile.py --target web -o build/sample
ZIRAN_WEB_STOCK="$packs" ./ziran build build/sample-web.zx --target web -o build/offline
python3 -B tests/zx-image/web_providers.py "$packs"
```

Python source parsing still uses Python 3. The last check builds both Python
fixtures and compares native and Chromium output before and after edits. It
traces the ZX-to-web step with an empty PATH. Fixed console and view builds can
include native SDK services and browser service adapters. For a view with a
browser adapter, the compiler regenerates the callback export names on every
build and binds them to the image checksum. Set `ZIRAN_WEB_PREVIEW=1` for
both preparation and consumption to build a separate live preview. Previews
resolve callbacks from each replacement image. Views exporting a mounted service
such as `GreetingService` use a distinct pack with the SDK apps adapter. Reload
the page after replacing a mounted preview image so the previous service binding
closes before the new one starts. Hosts that call `apps` or `embedded-app` use
an engine with the complete instruction set and scheduler because a guest can
require code absent from the host. Console and view applications using the
`host` window adapter keep the browser runtime for input and clipboard waits. Run `python3 -B tests/zx-image/web_guest_images.py`
to verify that changing a guest updates just the portable image. Service packs include
their own shell, selected manifests and adapter dependencies. Prepare a new
pack when changing the service list or locale requirements. Verify with
`python3 -B tests/zx-image/web_provider_services.py`. For HTTP, the compiler
checks the final image for request names listed in the service manifest. Prepare
separate packs for calls that wait for a response and calls that return immediately.
When a service declares `host-suspension`, every request can wait. The compiler
uses the active provider's declaration, so a `webExecutor` can run immediately
even if the document adapter waits. Check both paths with
`python3 -B tests/zx-image/web_provider_waits.py`.

With `ZIRAN_WEB_WAITS=0`, prepare a separate provider pack even for a plain
console. Keep the setting on both builds. Calls that require the browser to
wait stop with an error. `ZIRAN_WEB_WAITS=1` uses the default packs. Run
`node tests/zx-image/web_no_waits.mjs build/ziran-compile build/web-stock`
to compare source and offline LÖVE builds and exercise saves and wait errors
in Chromium.

SQLite is linked into its provider engine during preparation. A first preparation
can download the Emscripten SQLite port. With asset shells prepared, run
`python3 -B tests/zx-image/web_provider_sqlite.py build/web-stock` to compare
queries against two versions of a packaged database. AVIF, Cairo and Theora engines
include their upstream license notices. The LÖVE provider uses FreeType, JPEG,
Theora, embedded fonts and a browser audio adapter. Its suspending engine
stays whole. When a hosted console uses compiled units, the loader checks the
ZX digest before decoding the image or starting any adapters. OpenSSL is
linked during preparation using the SDK's pinned recipe. With console and
asset shells prepared, run `python3 -B tests/zx-image/web_provider_ports.py build/web-stock`
to check the decoders, paint service and Ed25519 example in Chromium.

A service with `"web": null` stays unavailable in the browser. Its manifest
is still a pack input. Prepare again if the service gains a web implementation.
Run `python3 -B tests/zx-image/web_unbound.py` for fixed and preview builds of
console and document applications.

For freestanding C services, preparation uses Clang and wasm-ld once and checks
that each module exports memory and the four service functions without imports.
Before using that module offline, the driver checks the selected manifest,
source files, non-system headers, memory export and function signatures.
It rejects imports, start functions, incomplete function bodies and memory
smaller than the two 1 MiB bridge buffers. The browser validates the actual
buffer addresses before use. Keep project dependencies within the declared
provider directory or SDK. Prepare again when those inputs change. An explicit
`ZIRAN_WASM_CC` selects source compilation. Run
`python3 -B tests/zx-image/web_provider_c.py` to compare two service names
sharing a provider alongside a project-local browser adapter. The driver also
checks the adapter manifest and its bundled imports under the selected provider
directory. Changing an imported file requires preparing a new pack.
Projects outside the SDK can move with their prepared packs. Keep provider
paths relative to the project unchanged and point `ZIRAN_WEB_STOCK` at the
new pack directory. Prepare older project-local service packs once more to
replace keys that included the original absolute directory.

The SDK key derivation worker ships with its
verified module and engine. Run `python3 -B tests/zx-image/web_provider_worker.py build/web-stock`
to check the worker and its imports in Chromium. If a synchronous application selects
LLVM units, the provider pack also binds the complete ZX image and function
selection. File-only edits reuse that pack. A changed image or selection
requires preparation again. The browser verifies the image before startup.

For a whole-program engine, set `ZIRAN_WEB_AOT=1` both when preparing the
provider pack and when consuming it. This includes initializers and ignores
selection changes. It needs the same fixed ZX image and a compatible C engine.
A whole-program pack cannot replace a selective pack or a preview engine.
The preparation still uses LLVM and Emscripten. The offline build verifies the
pack and writes the already linked engine without invoking either tool.

### Application files in fixed builds

Run `node --experimental-transform-types tools/web/stock.ts build/web-stock --assets`
to add filesystem engines and shells. For native provider packs also set
`ZIRAN_WEB_PREPARE_ASSETS=1` during provider preparation. Leave `ZIRAN_WEB_ASSETS`
unset until building the application. Then set it to a staging directory for
one build or edit. The compiler writes a deterministic archive and embeds its
SHA-256 in the entry script. The browser verifies it before mounting `/app`.
Serve the page over HTTPS or localhost for Web Crypto. The directory may
contain regular files and directories, including empty ones. Symbolic links
are rejected. Check with `python3 -B tests/zx-image/web_assets.py build/web-stock`.

For editor builds combine `--preview --assets` when preparing the shells.
Set `ZIRAN_WEB_PREVIEW=1` for both provider preparation and application builds.
The preview engine keeps pattern support and mounts the same archive into
each new instance on hot reload. Rebuild the page after changing files. Add
`--preview` to the asset check to exercise Lua file reads across a live edit.

### Compile a numeric function directly to Wasm

For a fixed stock build, set `ZIRAN_WEB_TYPED` to one unique function name
or `@selected` to compile the project and package `compiled-functions.txt`
selection in image order. The selected functions share one module and common
callees. An empty selection or a single unsupported entry rejects the group.
For stock engines, synchronous lists of supported numeric functions compile
directly by default. A matching image-specific provider pack takes precedence.
To reuse an engine across numeric edits, prepare it without a function list.
For other synchronous lists, set `ZIRAN_WEB_PREPARE_PROVIDER` during a source
build, even for an app without providers. The pack matches that exact image and
selection. When `ZIRAN_WEB_STOCK` explicitly selects a directory, an unsupported
list without a matching pack stops before launching Node. Use `ZIRAN_WEB_ENGINE=build`
for the LLVM source build or `@selected` to require direct compilation. Run
`python3 -B tests/zx-image/web_compiled_list.py` to check both kinds of lists.
The native driver emits `NAME-typed.wasm` alongside the unchanged ZX image.
The function and all direct callees must use supported numeric operations.
For groups with multiple functions, the driver caches unlinked Wasm bodies.
After an edit it checks the operands, types, source lines and direct call
signatures of each function and links unchanged bodies with the new indices.
The local `web-typed-bodies` cache holds up to 32 snapshots of 4 MiB each.
A missing or damaged snapshot causes a fresh compile.
Hosted consoles can use these functions alongside browser services. A caller
can wait for a host service between numeric calls and reuse the same provider
pack after editing the numeric code. The selected functions and their callees
must still be synchronous. `python3 -B tests/zx-image/web_provider_waits.py`
checks a recursive function on both sides of a browser wait. The browser checks the image and module before starting those adapters. Numeric
globals are resolved by module and slot at runtime. They share their values
with interpreted code. Dynamic globals, service calls and suspension inside
the selected functions remain unsupported.
Typed loads and stores use the engine’s checked C memory. The module imports
the shared memory only when needed and reloads the arena location after calls
that can grow it.
An unknown, ambiguous or unsupported name fails the build. Preview and site
outputs cannot use this option.

The browser checks both SHA-256 digests before initializing the program. Serve
from a secure context such as HTTPS or localhost for Web Crypto. The module
exports `run`, `run1` and so on, each taking the current ZX call depth followed
by the function arguments.
It imports named helpers from `zx.typed.v1`. The engine supplies those helpers
and a small adapter for its own frame layout. Rebuild older packs before use.

```sh
ZIRAN_WEB_TYPED=fib ./ziran build tests/zx-image/live_code/memory.c --target web -o build/numbers
CHROMIUM=/usr/bin/chromium node tests/zx-image/web_typed.mjs "$PWD/build/web-stock"
```

The test uses Linux strace and a prepared console pack. It compares native and
Chromium results, checks deterministic builds and exercises damaged inputs.
