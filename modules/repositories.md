# Repository boundaries

`ziran/ziran` is the SDK. It brings together the tools, runners, shared UI
layout, platform adapters, packaging, examples and integration tests. A checkout
uses the repository revisions pinned at the paths below.

From the SDK root, `npm run check:all -- repositories` checks the pins, links,
graphical dependencies and provider inputs. It also runs the UI and platform
regressions. To run either suite independently on Linux, use `sh tests/run.sh`
from `src/ui` or `src/platform`. Use `npm run check:all -- --list` to see
all check groups and their commands.

| Checkout path | Repository | Responsibility |
| --- | --- | --- |
| `src/compiler` | [ziran/ziran-compiler](https://git.waozi.xyz/ziran/ziran-compiler) | Compile source and emit ZX01 or native code |
| `src/compiler/shared/jvm` | [ziran/ziran-compiler-jvm](https://git.waozi.xyz/ziran/ziran-compiler-jvm) | Shared JVM tables and support for Java and Kotlin |
| `src/compiler/frontends/c99` | [ziran/ziran-compiler-c99](https://git.waozi.xyz/ziran/ziran-compiler-c99) | C99 compiler frontend and tests |
| `src/compiler/frontends/go` | [ziran/ziran-compiler-go](https://git.waozi.xyz/ziran/ziran-compiler-go) | Go compiler frontend and tests |
| `src/compiler/frontends/java` | [ziran/ziran-compiler-java](https://git.waozi.xyz/ziran/ziran-compiler-java) | Java compiler frontend and tests |
| `src/compiler/frontends/kotlin` | [ziran/ziran-compiler-kotlin](https://git.waozi.xyz/ziran/ziran-compiler-kotlin) | Kotlin compiler frontend and tests |
| `src/compiler/frontends/lua` | [ziran/ziran-compiler-lua](https://git.waozi.xyz/ziran/ziran-compiler-lua) | Lua compiler frontend and tests |
| `src/compiler/frontends/pascalscript` | [ziran/ziran-compiler-pascalscript](https://git.waozi.xyz/ziran/ziran-compiler-pascalscript) | Pascal Script compiler frontend and tests |
| `src/compiler/frontends/python` | [ziran/ziran-compiler-python](https://git.waozi.xyz/ziran/ziran-compiler-python) | Python compiler frontend and tests |
| `src/compiler/frontends/typescript` | [ziran/ziran-compiler-typescript](https://git.waozi.xyz/ziran/ziran-compiler-typescript) | TypeScript and JavaScript compiler frontend and tests |
| `src/ui` | [ziran/ziran-ui](https://git.waozi.xyz/ziran/ziran-ui) | Portable controls, layout, HTML and CSS |
| `src/platform` | [ziran/ziran-platform](https://git.waozi.xyz/ziran/ziran-platform) | Native and web host implementations and GPU providers |
| `zx-runtime` | [ziran/zx-runtime](https://git.waozi.xyz/ziran/zx-runtime) | Validate, load and execute images |
| `tests/coverage` | [ziran/coverage](https://git.waozi.xyz/ziran/coverage) | Optional language and library tests, standards fixtures and API inventories |
| `website` | [ziran/website](https://git.waozi.xyz/ziran/website) | Build and publish ziran.run from pinned SDK inputs |
| `zx-runner` | [ziran/zx-runner](https://git.waozi.xyz/ziran/zx-runner) | Provide installable ZX hosts and runner profiles for Linux, Windows, Android, macOS, iOS and web |
| `spec/zx-spec` | [ziran/zx-spec](https://git.waozi.xyz/ziran/zx-spec) | Define the format and supply conformance tests |
| `tools/vscode` | [ziran/ziran-vscode](https://git.waozi.xyz/ziran/ziran-vscode) | Provide editor support |

Check the target of a symbolic link before editing. For example,
`src/zx/execute.c` points into the runtime and `docs/zx/image.md` points into
the specification. Commit the change in the repository that owns the target,
then update its SDK pin and check the affected consumers.

Generic applications belong in `kryon`. Product apps stay with their owners,
including `waozi`. [Taiji](https://git.waozi.xyz/taijios/taiji) consumes the
runtime through `Projects/ziran/ziran`. Its checkout is `Projects/taijios/taiji`.

## SDK modules

Generic modules live in public `ziran` repositories and use the `ziran`
registry namespace. The SDK pins each one under `modules/`.

| Checkout path | Repository |
| --- | --- |
| `modules/app` | [ziran/app](https://git.waozi.xyz/ziran/app) |
| `modules/argon2id` | [ziran/argon2id](https://git.waozi.xyz/ziran/argon2id) |
| `modules/asm` | [ziran/asm](https://git.waozi.xyz/ziran/asm) |
| `modules/assets` | [ziran/assets](https://git.waozi.xyz/ziran/assets) |
| `modules/audio` | [ziran/audio](https://git.waozi.xyz/ziran/audio) |
| `modules/avif` | [ziran/avif](https://git.waozi.xyz/ziran/avif) |
| `modules/bytes` | [ziran/bytes](https://git.waozi.xyz/ziran/bytes) |
| `modules/camera` | [ziran/camera](https://git.waozi.xyz/ziran/camera) |
| `modules/charts` | [ziran/charts](https://git.waozi.xyz/ziran/charts) |
| `modules/clipboard` | [ziran/clipboard](https://git.waozi.xyz/ziran/clipboard) |
| `modules/color` | [ziran/color](https://git.waozi.xyz/ziran/color) |
| `modules/counter` | [ziran/counter](https://git.waozi.xyz/ziran/counter) |
| `modules/cpp` | [ziran/cpp](https://git.waozi.xyz/ziran/cpp) |
| `modules/crypto` | [ziran/crypto](https://git.waozi.xyz/ziran/crypto) |
| `modules/csv` | [ziran/csv](https://git.waozi.xyz/ziran/csv) |
| `modules/cui` | [ziran/cui](https://git.waozi.xyz/ziran/cui) |
| `modules/desktop` | [ziran/desktop](https://git.waozi.xyz/ziran/desktop) |
| `modules/direct2d` | [ziran/direct2d](https://git.waozi.xyz/ziran/direct2d) |
| `modules/device-secret` | [ziran/device-secret](https://git.waozi.xyz/ziran/device-secret) |
| `modules/duckdb` | [ziran/duckdb](https://git.waozi.xyz/ziran/duckdb) |
| `modules/ed25519` | [ziran/ed25519](https://git.waozi.xyz/ziran/ed25519) |
| `modules/elf` | [ziran/elf](https://git.waozi.xyz/ziran/elf) |
| `modules/embedded-app` | [ziran/embedded-app](https://git.waozi.xyz/ziran/embedded-app) |
| `modules/files` | [ziran/files](https://git.waozi.xyz/ziran/files) |
| `modules/formula` | [ziran/formula](https://git.waozi.xyz/ziran/formula) |
| `modules/gdx` | [ziran/gdx](https://git.waozi.xyz/ziran/gdx) |
| `modules/gltf` | [ziran/gltf](https://git.waozi.xyz/ziran/gltf) |
| `modules/gnumeric` | [ziran/gnumeric](https://git.waozi.xyz/ziran/gnumeric) |
| `modules/graphics` | [ziran/graphics](https://git.waozi.xyz/ziran/graphics) |
| `modules/gtk3` | [ziran/gtk3](https://git.waozi.xyz/ziran/gtk3) |
| `modules/host` | [ziran/host](https://git.waozi.xyz/ziran/host) |
| `modules/http` | [ziran/http](https://git.waozi.xyz/ziran/http) |
| `modules/i18n` | [ziran/i18n](https://git.waozi.xyz/ziran/i18n) |
| `modules/icons` | [ziran/icons](https://git.waozi.xyz/ziran/icons) |
| `modules/image-folders` | [ziran/image-folders](https://git.waozi.xyz/ziran/image-folders) |
| `modules/json` | [ziran/json](https://git.waozi.xyz/ziran/json) |
| `modules/kanban` | [ziran/kanban](https://git.waozi.xyz/ziran/kanban) |
| `modules/libpq` | [ziran/libpq](https://git.waozi.xyz/ziran/libpq) |
| `modules/love` | [ziran/love](https://git.waozi.xyz/ziran/love) |
| `modules/lua` | [ziran/lua](https://git.waozi.xyz/ziran/lua) |
| `modules/math` | [ziran/math](https://git.waozi.xyz/ziran/math) |
| `modules/mesh` | [ziran/mesh](https://git.waozi.xyz/ziran/mesh) |
| `modules/migrate` | [ziran/migrate](https://git.waozi.xyz/ziran/migrate) |
| `modules/mldsa44` | [ziran/mldsa44](https://git.waozi.xyz/ziran/mldsa44) |
| `modules/mui` | [ziran/mui](https://git.waozi.xyz/ziran/mui) |
| `modules/mysql` | [ziran/mysql](https://git.waozi.xyz/ziran/mysql) |
| `modules/namespace` | [ziran/namespace](https://git.waozi.xyz/ziran/namespace) |
| `modules/ocr` | [ziran/ocr](https://git.waozi.xyz/ziran/ocr) |
| `modules/oqs` | [ziran/oqs](https://git.waozi.xyz/ziran/oqs) |
| `modules/paint` | [ziran/paint](https://git.waozi.xyz/ziran/paint) |
| `modules/pcre2` | [ziran/pcre2](https://git.waozi.xyz/ziran/pcre2) |
| `modules/pdf` | [ziran/pdf](https://git.waozi.xyz/ziran/pdf) |
| `modules/place` | [ziran/place](https://git.waozi.xyz/ziran/place) |
| `modules/print` | [ziran/print](https://git.waozi.xyz/ziran/print) |
| `modules/numpy` | [ziran/numpy](https://git.waozi.xyz/ziran/numpy) |
| `modules/pillow` | [ziran/pillow](https://git.waozi.xyz/ziran/pillow) |
| `modules/python` | [ziran/python](https://git.waozi.xyz/ziran/python) |
| `modules/python-argparse` | [ziran/python-argparse](https://git.waozi.xyz/ziran/python-argparse) |
| `modules/python-binascii` | [ziran/python-binascii](https://git.waozi.xyz/ziran/python-binascii) |
| `modules/python-codecs` | [ziran/python-codecs](https://git.waozi.xyz/ziran/python-codecs) |
| `modules/python-collections` | [ziran/python-collections](https://git.waozi.xyz/ziran/python-collections) |
| `modules/python-colorsys` | [ziran/python-colorsys](https://git.waozi.xyz/ziran/python-colorsys) |
| `modules/python-compression` | [ziran/python-compression](https://git.waozi.xyz/ziran/python-compression) |
| `modules/python-contextvars` | [ziran/python-contextvars](https://git.waozi.xyz/ziran/python-contextvars) |
| `modules/python-csv` | [ziran/python-csv](https://git.waozi.xyz/ziran/python-csv) |
| `modules/python-datetime` | [ziran/python-datetime](https://git.waozi.xyz/ziran/python-datetime) |
| `modules/python-difflib` | [ziran/python-difflib](https://git.waozi.xyz/ziran/python-difflib) |
| `modules/python-html` | [ziran/python-html](https://git.waozi.xyz/ziran/python-html) |
| `modules/python-io` | [ziran/python-io](https://git.waozi.xyz/ziran/python-io) |
| `modules/python-itertools` | [ziran/python-itertools](https://git.waozi.xyz/ziran/python-itertools) |
| `modules/python-keyword` | [ziran/python-keyword](https://git.waozi.xyz/ziran/python-keyword) |
| `modules/python-pathlib` | [ziran/python-pathlib](https://git.waozi.xyz/ziran/python-pathlib) |
| `modules/python-random` | [ziran/python-random](https://git.waozi.xyz/ziran/python-random) |
| `modules/python-re` | [ziran/python-re](https://git.waozi.xyz/ziran/python-re) |
| `modules/python-shlex` | [ziran/python-shlex](https://git.waozi.xyz/ziran/python-shlex) |
| `modules/python-statistics` | [ziran/python-statistics](https://git.waozi.xyz/ziran/python-statistics) |
| `modules/python-string` | [ziran/python-string](https://git.waozi.xyz/ziran/python-string) |
| `modules/python-struct` | [ziran/python-struct](https://git.waozi.xyz/ziran/python-struct) |
| `modules/python-urllib` | [ziran/python-urllib](https://git.waozi.xyz/ziran/python-urllib) |
| `modules/pyyaml` | [ziran/pyyaml](https://git.waozi.xyz/ziran/pyyaml) |
| `modules/javascript` | [ziran/javascript](https://git.waozi.xyz/ziran/javascript) |
| `modules/marked` | [ziran/marked](https://git.waozi.xyz/ziran/marked) |
| `modules/requests` | [ziran/requests](https://git.waozi.xyz/ziran/requests) |
| `modules/tkinter` | [ziran/tkinter](https://git.waozi.xyz/ziran/tkinter) |
| `modules/raylib` | [ziran/raylib](https://git.waozi.xyz/ziran/raylib) (raylib and raygui) |
| `modules/private-storage` | [ziran/private-storage](https://git.waozi.xyz/ziran/private-storage) |
| `modules/process` | [ziran/process](https://git.waozi.xyz/ziran/process) |
| `modules/qr` | [ziran/qr](https://git.waozi.xyz/ziran/qr) |
| `modules/raster` | [ziran/raster](https://git.waozi.xyz/ziran/raster) |
| `modules/react` | [ziran/react](https://git.waozi.xyz/ziran/react) |
| `modules/records` | [ziran/records](https://git.waozi.xyz/ziran/records) |
| `modules/rpc` | [ziran/rpc](https://git.waozi.xyz/ziran/rpc) |
| `modules/scroll` | [ziran/scroll](https://git.waozi.xyz/ziran/scroll) |
| `modules/server` | [ziran/server](https://git.waozi.xyz/ziran/server) |
| `modules/sql` | [ziran/sql](https://git.waozi.xyz/ziran/sql) |
| `modules/sqlite` | [ziran/sqlite](https://git.waozi.xyz/ziran/sqlite) |
| `modules/statistics` | [ziran/statistics](https://git.waozi.xyz/ziran/statistics) |
| `modules/spreadsheet` | [ziran/spreadsheet](https://git.waozi.xyz/ziran/spreadsheet) |
| `modules/storage` | [ziran/storage](https://git.waozi.xyz/ziran/storage) |
| `modules/sync` | [ziran/sync](https://git.waozi.xyz/ziran/sync) |
| `modules/tasks` | [ziran/tasks](https://git.waozi.xyz/ziran/tasks) |
| `modules/terminal` | [ziran/terminal](https://git.waozi.xyz/ziran/terminal) |
| `modules/ip` | [ziran/ip](https://git.waozi.xyz/ziran/ip) |
| `modules/tcpip` | [ziran/tcpip](https://git.waozi.xyz/ziran/tcpip) |
| `modules/text` | [ziran/text](https://git.waozi.xyz/ziran/text) |
| `modules/theme` | [ziran/theme](https://git.waozi.xyz/ziran/theme) |
| `modules/three` | [ziran/three](https://git.waozi.xyz/ziran/three) |
| `modules/time` | [ziran/time](https://git.waozi.xyz/ziran/time) |
| `modules/tray` | [ziran/tray](https://git.waozi.xyz/ziran/tray) |
| `modules/ui` | [ziran/ui](https://git.waozi.xyz/ziran/ui) |
| `modules/wasm4` | [ziran/wasm4](https://git.waozi.xyz/ziran/wasm4) |
| `modules/websocket` | [ziran/websocket](https://git.waozi.xyz/ziran/websocket) |
| `modules/x25519` | [ziran/x25519](https://git.waozi.xyz/ziran/x25519) |
| `modules/zip` | [ziran/zip](https://git.waozi.xyz/ziran/zip) |

The `mesh`, `crypto` and `oqs` repositories preserve the Git history of both
the original implementations and their current C modules. The Ziran
organization and generic module repositories use the existing Ziran logo.
Waozi apps retain their own identities.

## Source development

Git tracks the compiler, specification, runtime, runner and platform repositories.
Ziran manages the independent module repositories in `modules/`. They are ignored
by the SDK's Git index. Existing module checkouts can stay in place.

```sh
git submodule update --init --recursive
./ziran modules install               # compiler and command-line runner
./ziran modules install sqlite react  # add packages and their dependencies
./ziran modules install --all         # every recorded revision
./ziran modules update                # all current master tips, then write versions.json
```

`install` reads [versions.json](versions.json) and fetches missing commits shallowly.
It reuses local commits offline. Use `--history` for publication. `update` checks
all manifests before moving checkouts. If upstream commits disagree about a
dependency, it reports the conflict and keeps the recorded versions. It never
pushes changes. Existing `master` branches can only fast-forward. Ziran leaves
other development branches and local edits in place and reports blocked moves.

For a full layout check, include the optional website and coverage suites with
`git submodule update --init --checkout -- website tests/coverage` and install all modules.
Develop on `master` in the module that owns a change. Verify and push it first.
Use `python3 tools/packages/align.py raise NAME --dry-run` to inspect dependent
pins. The same command without `--dry-run` updates and pushes the affected
manifests and SDK lock. App repositories keep their own histories and locks.

## Published ZX packages

Each generic module declares public entries, dependencies, host providers and
assets in `zx-package.json`. Its Gitea workflow builds a candidate using
Ziran's current compiler. Ziran publishes the cohort pinned in its Git tree as
commit-addressed packages. One owner index advances the cohort's `latest`
versions atomically after the artifacts pass byte verification.

Declare dependencies in `ziran.toml` and run `ziran update` to resolve the
latest published packages into `ziran.lock`. Imports such as
`ziran/text/utf8` use the pinned ZX image in the consumer's `modules/`.
Run `ziran install` after cloning to restore and verify the locked files.
See [packaging](../docs/packaging.md) for app commands and
[ZX package publishing](../tools/packages/README.md) for registry commands.

An installed application is a separate composition boundary. All consumers
call the current installation for a stable application ID; portable library
packages are not private copies of an app. `modules/app/README.md` documents
implemented platforms and the shared installation contract.

## Compatibility with older clients

The SDK ships `ziran/ed25519/keys` for signing and verification and `ziran/x25519/keys`
for key agreement. Mesh accepts Ed25519 device and delegate proofs from older
Inner Breeze (Inbe) and Breeze clients through December 12, 2027 UTC. New Mesh
clients use ML-DSA-44 for account and device signatures and ML-KEM-768 for
collection key envelopes.
