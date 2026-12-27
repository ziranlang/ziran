# Browser installed applications

This directory holds the browser half of the installed-application
contract: the web provider of the reserved `apps` service binding, an
installer page for the shared store and one end-to-end browser test. The
generic consumer entry point stays in `modules/app/installed.ts`; the
native registry implementation stays in `src/zx/apps.c`. Nothing here
bundles or substitutes an installed application.

## Layout

    service/apps/web.ts         provider entry: snapshot load, prepare(), call
    installer/install.html      installer page
    installer/install.js        install(metadata, base64Artifact, base64Service?), list()
    tests/fixture/greeting.ts       installed application revision 1
    tests/fixture/greeting_v2.ts    installed application revision 2
    tests/consumer.tsx          shared consumer view (built twice)
    tests/consumer-a.tsx        consumer A entry
    tests/consumer-b.tsx        consumer B entry
    tests/probe.js              direct store calls for the browser test
    tests/e2e.py                browser end-to-end test
    tests/test_node_release.py  signed packet and history tests

## Store design

`src/platform/web/installed.ts` keeps the native registry layout of
`src/zx/apps.c` inside the origin's Cache Storage under the cache name
`ziran-apps`:

    __ziran-apps/<id>/current                       install.json pointer
    __ziran-apps/<id>/revisions/<seq>/artifact.zx   ZX image bytes
    __ziran-apps/<id>/revisions/<seq>/service.js    optional host provider

Keys are origin-rooted absolute URLs, so every page of the origin resolves
the same records regardless of its own document path. An installation
holds a Web Lock for the application ID, stores the verified image and provider,
then flips the current pointer. A concurrent reader always observes one
complete revision. Pages refresh
their snapshot after installing and whenever another document reports an
installation over the `ziran-apps` BroadcastChannel.

`installBrowserApp` mirrors `tools/install-app`: it validates the stable
id (`^[a-z][a-z0-9-]{0,62}$`, `apps` reserved), api and sequence ranges,
artifact name, sha256 digest and the ZX01 header, rejects a lower sequence
as a downgrade, accepts the same sequence only for identical bytes and
metadata, and rejects an existing revision with different content. A
service call mirrors `zx_apps_service`: the envelope is validated, the
metadata is compared with the request, the digest is re-verified, and the
artifact runs in a child runtime without host capabilities (no output,
data, clock or service host), so an installed application cannot resolve
further installed applications. The child is cached per (sequence, digest,
api) and dropped on any change. An app can supply a self-contained, trusted same-origin
ES module pinned by `service_sha256`. The module declares its exact `identity`,
one non-reserved `binding`, and a `prepare()` function with `call` and `dispose`.
The store hashes the module during install and load, and only the ZX child for
that revision can call its binding. Identity probes (`"api"` must answer
`{"id":..,"api":..}`), the 16 MiB image limit, the 1 MiB envelope limit
and the 4096-byte pointer limit match the native contract. Broken
installations report unavailable with one `ziran: installed app <id>: ...`
console note; there is no bundled copy and no fallback.

Install metadata can include a `capabilities` object mapping contract IDs to
positive integer versions. The mapping is immutable within a revision.
Discovery only returns verified, currently installed providers whose identity
matches the record and whose mapping contains the requested version.

## Installed browser apps with a window

Build a browser installation with `tools/install-app --web ../../waozi/diary`.
The output directory contains the web application and an `install.json` for
its exact `index-web.zx`. Serve that directory and the installer on one secure
origin. Enter `/diary/` on the installer page, install, and follow the link
to start its runtime. Scripts on the installer page can call
`window.zxApps.installFrom('/diary/')`. Deploy updated bytes with a new manifest
sequence so consumers can resolve the replacement.

Only one mounted tab with the current image handles requests for each
app. The browser verifies the recorded revision before dispatch and before
delivering the reply. The tab holding that registration continues servicing
requests and advancing its app while another tab is visible. If the provider
closes during a request, subsequent requests may find another mounted tab.
The in-flight request expires without replay. A successful explicit open
selects the view in the provider's tab and asks the browser to bring that tab
forward.

## Build and test

From the checkout root:

    ./ziran build tools/apps/tests/fixture/greeting.ts \
      -o tools/apps/build/apps/greeting-v1/greeting.zx
    ./ziran build tools/apps/tests/fixture/greeting_v2.ts \
      -o tools/apps/build/apps/greeting-v2/greeting.zx
    ./ziran build tools/apps/tests/consumer-a.tsx --target web \
      -o tools/apps/build/site/consumer-a/index
    ./ziran build tools/apps/tests/consumer-b.tsx --target web \
      -o tools/apps/build/site/consumer-b/index
    node_modules/.bin/esbuild tools/apps/installer/install.js \
      --bundle --format=esm --platform=browser --target=es2022 \
      --outfile=tools/apps/build/site/installer/install.js
    cp tools/apps/installer/install.html tools/apps/build/site/installer/index.html
    node_modules/.bin/esbuild tools/apps/tests/probe.js \
      --bundle --format=esm --platform=browser --loader:.wasm=binary \
      --outfile=tools/apps/build/site/probe.js
    python3 tools/apps/tests/e2e.py
    python3 tools/apps/tests/test_node_release.py

Each consumer bundle carries its own copy of the store module and the ZX
runtime (esbuild bundles the registry's `web.ts` with its
imports); all copies share one origin store, which is what the e2e test
exercises. Type checking: `node_modules/.bin/tsc -p tools/apps/tsconfig.json`.

## Boundaries

- The store is per origin. A page served over an insecure origin has no
  Cache Storage, so installed applications stay unavailable there with one
  console note; there is no localStorage substitute. Cross-origin pages
  share nothing, exactly like separate native registry roots.
- The web compiler resolves the reserved `apps` binding automatically. Other
  service bindings use the consumer's own descriptors.
- `make -f ../../waozi/dew/Makefile web-service` builds Dew's install record from
  its shared `ziran.toml` revision and real browser service. Supply the record's
  `metadata`, `artifact` and `service` fields to `window.zxApps.install` on the
  origin that serves its consumers.

## Installed desktop apps

For an app with a window and private account state, set `ui = true` in
`[app]`. `tools/install-app` builds both the portable ZX image and the Linux
executable, records their SHA-256 digests and publishes the revision together.
`tools/open-app <id>` verifies and opens the executable from the current
registry revision. The app's running window owns the service. A second
instance of the same revision cannot register another listener.

The desktop client checks the digest of the current ZX image, the socket
peer's Unix user and executable, and the service's API identity. Requests
run on the provider's UI thread. Replacement changes the registered endpoint
and the previous process refuses additional requests. Close the window to
stop serving requests. A provider can honor an explicit open request by
selecting a view and bringing its window forward.

Android apps can declare `com.ziran.app.InstalledServiceProvider` with an
`org.ziranlang.installedapp.<id>` authority, an integer installed API, and
integer `org.ziranlang.installed-contract.<contract>` metadata. The running
provider initializes the app's runtime without opening a window and routes
messages to its service export. An explicit open can attach the Activity to
that runtime. Private calls from the shared provider class require the caller
and provider package signatures to match. Each app validates the account
scope before exposing private data.

## Node application releases

`scripts/node_release.py` signs and imports single-module Mesh release-v2
packets. `node_app_release` reads `NAME.zx` from the caller's build directory
and signs the release using the version, sequence and APIs in its `node_apps`
ledger. Set `zx_revision` to `1` or `2`. Signing and import check the ZX01
magic, revision, total byte count and feature bits (`7`). The caller supplies
an Ed25519 key and a publisher pin whose `node_app_ids` names the app.

`import_node_app` takes four members under the app ID: the digest-named `.zx`,
its `.release-v2.json` lookup, `release-SEQUENCE.json` and `latest-v2.json`.
The three descriptors must match byte for byte. An import verifies the
signature, module digest, size and current image header, then updates the
store under its per-app lock. History includes only ZX01 images and keeps
the newest signed module for each pair of host and module APIs. Hosts
request `format=zx&zx=4` on both `latest` and `history`. The caller handles
node registration and any required product gate before importing into a
served store.
