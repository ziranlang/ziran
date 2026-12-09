# Repository boundaries

Tao keeps the C compiler, execution engine, native UI and platform adapters in
`ziran/tao`. Every generic SDK module is maintained in its own repository in
the Ziran organization and mounted under `modules/` as a pinned Git submodule.
Released Waozi applications have separate repositories in `waozi-apps` and are
mounted under `apps/waozi/`. Small demonstrations stay under `examples/`.

| Checkout path | Repository |
| --- | --- |
| `modules/app` | [ziran/app](https://git.waozi.xyz/ziran/app) |
| `modules/argon2id` | [ziran/argon2id](https://git.waozi.xyz/ziran/argon2id) |
| `modules/assets` | [ziran/assets](https://git.waozi.xyz/ziran/assets) |
| `modules/audio` | [ziran/audio](https://git.waozi.xyz/ziran/audio) |
| `modules/avif` | [ziran/avif](https://git.waozi.xyz/ziran/avif) |
| `modules/bytes` | [ziran/bytes](https://git.waozi.xyz/ziran/bytes) |
| `modules/charts` | [ziran/charts](https://git.waozi.xyz/ziran/charts) |
| `modules/color` | [ziran/color](https://git.waozi.xyz/ziran/color) |
| `modules/clipboard` | [ziran/clipboard](https://git.waozi.xyz/ziran/clipboard) |
| `modules/counter` | [ziran/counter](https://git.waozi.xyz/ziran/counter) |
| `modules/crypto` | [ziran/crypto-module](https://git.waozi.xyz/ziran/crypto-module) |
| `modules/csv` | [ziran/csv](https://git.waozi.xyz/ziran/csv) |
| `modules/ed25519` | [ziran/ed25519](https://git.waozi.xyz/ziran/ed25519) |
| `modules/files` | [ziran/files](https://git.waozi.xyz/ziran/files) |
| `modules/formula` | [ziran/formula](https://git.waozi.xyz/ziran/formula) |
| `modules/graphics` | [ziran/graphics](https://git.waozi.xyz/ziran/graphics) |
| `modules/gnumeric` | [ziran/gnumeric](https://git.waozi.xyz/ziran/gnumeric) |
| `modules/host` | [ziran/host](https://git.waozi.xyz/ziran/host) |
| `modules/http` | [ziran/http](https://git.waozi.xyz/ziran/http) |
| `modules/i18n` | [ziran/i18n](https://git.waozi.xyz/ziran/i18n) |
| `modules/icons` | [ziran/icons](https://git.waozi.xyz/ziran/icons) |
| `modules/json` | [ziran/json](https://git.waozi.xyz/ziran/json) |
| `modules/kanban` | [ziran/kanban](https://git.waozi.xyz/ziran/kanban) |
| `modules/love` | [ziran/love](https://git.waozi.xyz/ziran/love) |
| `modules/math` | [ziran/math](https://git.waozi.xyz/ziran/math) |
| `modules/migrate` | [ziran/migrate](https://git.waozi.xyz/ziran/migrate) |
| `modules/mesh` | [ziran/mesh-module](https://git.waozi.xyz/ziran/mesh-module) |
| `modules/mldsa44` | [ziran/mldsa44](https://git.waozi.xyz/ziran/mldsa44) |
| `modules/mui` | [ziran/mui](https://git.waozi.xyz/ziran/mui) |
| `modules/namespace` | [ziran/namespace](https://git.waozi.xyz/ziran/namespace) |
| `modules/oqs` | [ziran/oqs-module](https://git.waozi.xyz/ziran/oqs-module) |
| `modules/paint` | [ziran/paint](https://git.waozi.xyz/ziran/paint) |
| `modules/place` | [ziran/place](https://git.waozi.xyz/ziran/place) |
| `modules/print` | [ziran/print](https://git.waozi.xyz/ziran/print) |
| `modules/process` | [ziran/process](https://git.waozi.xyz/ziran/process) |
| `modules/raster` | [ziran/raster](https://git.waozi.xyz/ziran/raster) |
| `modules/records` | [ziran/records](https://git.waozi.xyz/ziran/records) |
| `modules/rpc` | [ziran/rpc](https://git.waozi.xyz/ziran/rpc) |
| `modules/scroll` | [ziran/scroll](https://git.waozi.xyz/ziran/scroll) |
| `modules/statistics` | [ziran/statistics](https://git.waozi.xyz/ziran/statistics) |
| `modules/storage` | [ziran/storage](https://git.waozi.xyz/ziran/storage) |
| `modules/sync` | [ziran/sync](https://git.waozi.xyz/ziran/sync) |
| `modules/tasks` | [ziran/tasks](https://git.waozi.xyz/ziran/tasks) |
| `modules/text` | [ziran/text](https://git.waozi.xyz/ziran/text) |
| `modules/theme` | [ziran/theme](https://git.waozi.xyz/ziran/theme) |
| `modules/three` | [ziran/three](https://git.waozi.xyz/ziran/three) |
| `modules/time` | [ziran/time](https://git.waozi.xyz/ziran/time) |
| `modules/ui` | [ziran/ui](https://git.waozi.xyz/ziran/ui) |
| `apps/waozi/dew` | [waozi-apps/dew](https://git.waozi.xyz/waozi-apps/dew) |
| `apps/waozi/entity` | [waozi-apps/entity](https://git.waozi.xyz/waozi-apps/entity) |
| `apps/waozi/habits` | [waozi-apps/habits](https://git.waozi.xyz/waozi-apps/habits) |
| `apps/waozi/jungle` | [waozi-apps/jungle](https://git.waozi.xyz/waozi-apps/jungle) |
| `apps/waozi/shovey` | [waozi-apps/shovey](https://git.waozi.xyz/waozi-apps/shovey) |
| `apps/waozi/lumi` | [waozi-apps/lumi](https://git.waozi.xyz/waozi-apps/lumi) |
| `apps/kryon/explorer` | [kryon/explorer](https://git.waozi.xyz/kryon/explorer) |

The `mesh-module`, `crypto-module` and `oqs-module` repository names distinguish
these new Tao implementations from the existing Mesh server and legacy
cryptography repositories. Their local directory names remain `mesh`,
`crypto` and `oqs`. Existing history and original artwork attribution are
preserved. The Ziran organization and generic module repositories use the
existing Ziran logo; Waozi apps retain their own identities.

## Source development

Initialize the pinned checkout with:

```sh
git submodule update --init --recursive
```

Develop on `master` in the real module or app directory. Verify and push that
repository first, then commit its new Git pointer in Tao. A source checkout
stays pinned until its pointer is explicitly updated. Module repositories
retain the history extracted from their original paths in Tao. App
repositories retain their original branches and release tags.

## Published ZX packages

Each generic module declares public entries, dependencies, host providers and
assets in `zx-package.json`. Its Gitea workflow builds a candidate using
Tao's current compiler. Tao publishes the cohort pinned in its Git tree as
commit-addressed packages. Each package's `latest` updates atomically after
the cohort artifacts pass byte verification.

Run `./ziran pkg update` from a consumer manifest directory to resolve the
latest published packages into `ziran-packages.lock`. Explicit imports such as
`@ziran/text/utf8` use the pinned ZX image in the shared SDK cache. The compiler
verifies the cached manifest, image and interface against the lockfile; a
missing or changed artifact is an error. Updating packages is explicit and
never silently substitutes source or an older build. See
`../tools/packages/README.md` for registry, cache and publication commands.

An installed application is a separate composition boundary. All consumers
call the current installation for a stable application ID; portable library
packages are not private copies of an app. `modules/app/README.md` documents
implemented platforms and the shared installation contract.
