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
    tests/e2e.py                browser end-to-end test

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
artifact name, sha256 digest and the ZX02 magic, rejects a lower sequence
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

## Build and test

From the checkout root:

    ./ziran build tools/apps/tests/fixture/greeting.ts \
      -o tools/apps/build/apps/greeting-v1/greeting.zx
    ./ziran build tools/apps/tests/fixture/greeting_v2.ts \
      -o tools/apps/build/apps/greeting-v2/greeting.zx
    ./ziran build tools/apps/tests/consumer-a.tsx --target web \
      -o tools/apps/build/site/consumer-a
    ./ziran build tools/apps/tests/consumer-b.tsx --target web \
      -o tools/apps/build/site/consumer-b
    node_modules/.bin/esbuild tools/apps/installer/install.js \
      --bundle --format=esm --platform=browser --target=es2022 \
      --outfile=tools/apps/build/site/installer/install.js
    cp tools/apps/installer/install.html tools/apps/build/site/installer/index.html
    python3 tools/apps/tests/e2e.py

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
- `make -f apps/waozi/dew/Makefile web-service` builds Dew's install record from
  its shared `ziran.toml` revision and real browser service. Supply the record's
  `metadata`, `artifact` and `service` fields to `window.zxApps.install` on the
  origin that serves its consumers.
