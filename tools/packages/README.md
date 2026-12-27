# ZX packages

Every generic module repository in the `ziran` organization is a ZX
package. This directory holds the package tooling (`zxpm`), the reusable
CI workflow template, and the end-to-end fixtures. It is intentionally
separate from the compiler: `zxpm` drives the current `./ziran` launcher,
and the compiler keeps doing the actual source build.

The core repository is `ziran/ziran`. Package repositories live as
`ziran/<module>` on the same Gitea host (`https://git.waozi.xyz`). Use
`ziran/mesh`, `ziran/crypto` and `ziran/oqs` for new dependencies. Exact locks
for earlier package names can still resolve their immutable versions.

## Package manifest

Each module repository root carries a `zx-package.json`:

```json
{
  "format": 1,
  "name": "ziran/text",
  "description": "UTF-8 codecs and byte-length helpers",
  "entries": {
    "utf8": { "source": "utf8.ts", "kind": "library" },
    "ascii": { "source": "ascii.ts", "kind": "library" }
  },
  "dependencies": { "ziran/bytes": "latest" },
  "hosts": { "service": "service.json", "include": ["vendor.c"] },
  "assets": ["theme.css"]
}
```

- `name` is `owner/package` and matches the Gitea repository.
- `entries` lists every public image. The key is the file base name
  (letters, digits, hyphen, underscore); the source is a package-relative
  `.c`, `.ts` or `.tsx` path. `kind` is `library` (default) or `app`. Each entry
  must produce at least one runtime function, so types-only files such as
  `types.ts` cannot be entries. Provider `web.ts` files named by
  `service.json` are host files, never entries.
- Every public image must use ZX01. The optional `imageFormat` field accepts
  only `"ZX01"` and requires at least one public entry. Build, publish, update
  and verify check the magic, version, file length and required feature word
  even when the field is absent.
- `dependencies` are peer packages: `"latest"`, a pinned full commit, or a
  pinned build (`<commit>+<toolchain>`), which selects one immutable build
  of that peer version.
- `hosts` packs provider material: with `service`, `service.json` plus
  every file it references (native/Android sources, Java files, the web
  provider). `native` packs `native.json` and its platform C sources.
  `include` adds extra files and directories, such as provider headers.
  Host-only modules (for example `ziran/host`) use `entries: {}` with `include`.
- `assets` packs UI files and CSS the compiler does not embed.

`entries` may be empty only when `hosts` or `assets` contribute files.

## Building

```sh
stage=$(mktemp -d /tmp/ziran-text.XXXXXXXX)
python3 tools/packages/zxpm.py build --root modules/text --out "$stage"
python3 tools/packages/zxpm.py verify --staged "$stage" --ziran ./ziran
```

The compiler launcher resolves as `--ziran`, then `ZIRAN_BIN`, then the
nearest `./ziran` above the package root, so in-tree modules use the
current core checkout automatically. Each entry is built with
`./ziran build <source> -o <key>.zx`, inspected with `./ziran inspect`, and
its exact API record is stored. Peer dependencies resolve to exact
published builds: a build-qualified pin resolves through the registry at
that exact build, a sibling checkout that matches a bare pin wins, and a
`latest` dependency resolves through the registry's published manifest.

By default, `build/packages/<commit>+<toolchain>/` receives one
`manifest.json`, one `<key>.zx` and `<key>.zx.d.ts` per entry, and a
deterministic `bundle.tar` with the host and asset files. Every file is
hashed with SHA-256. Builds record any uncommitted package or Ziran toolchain
sources in the manifest. Publishing requires a build from committed sources.

Use `verify --staged` on the directory printed by `build`. It checks image and
interface hashes, compares the image API with the manifest and checks each host
and asset file inside `bundle.tar`. It leaves the archive packed. A successful
check of a local build does not establish that its sources are clean enough to
publish.

## Registry credentials

Private package access needs a Gitea token scoped `write:repository,
write:package`. Every command resolves the credential in the same order:

1. the explicit `--token` argument;
2. the `ZIRAN_GITEA_TOKEN` environment variable;
3. the configured token file
   `${XDG_CONFIG_HOME:-~/.config}/ziran/package-token`.

The token file is consulted only when it exists and holds the plain
token text (create it with mode 600). A file that exists but cannot be
read or decoded is a hard error. Tokens are never printed and never
appear in error messages; only the standard credential paths above do.
The environment variable and the token file are only sent to the
default registry; pointing `--registry` at another host needs an
explicit `--token`, so configured credentials never leak elsewhere.

## Publishing

`python3 tools/packages/align.py check` lists every pin between modules that
differs from the commit in the SDK. It is part of `npm run check`: whoever
raises a module also raises the modules that pin it, in the same SDK push.
`python3 tools/packages/align.py raise NAME` does that after the module's own
push: it pins the module again in every module above it, commits and pushes
them in order, and then the SDK. It stops before the first change when a
repository has unpushed commits or an edited manifest, when pins would form a
cycle, or when a module calls a `zxv_` operation that the SDK's compiler does not
know; `check` reports that too. `--app DIRECTORY` also
pins and checks an app outside the SDK, and `--dry-run` only lists the modules.
A lock with `"local": true` works only beside the linked checkouts: `raise --app`
refuses to commit one and names the packages missing in `[sources]`, and
`check --app DIRECTORY` checks the lock that an app has committed. It also refuses
`"latest"` among the dependencies in the app's `ziran.toml` and `zx-package.json`.

For the pinned cohort, run `python3 tools/packages/cohort.py build`, then
`python3 tools/packages/cohort.py publish --dry-run` to preview publication.
Cohort staging lives under `${XDG_CACHE_HOME:-~/.cache}/ziran/cohort/<root-commit>/`.
`cohort.py publish` removes that staging directory after every immutable
artifact has been verified and all latest pointers have been recorded.

```sh
ZIRAN_GITEA_TOKEN=... python3 tools/packages/zxpm.py publish --root modules/text
```

Publishing requires a clean tree whose `HEAD` equals the staged commit.
The build also records whether the compiler inputs or any declared sibling
dependency contained uncommitted changes. For compiler inputs inside a
submodule, the index and checkout must match the committed gitlink and the
owning repository must track each input without local edits. Publication
refuses builds with dirty inputs.
Files upload to the Gitea generic registry under package `ziran/<module>`
with the build-qualified version (`<commit>+<toolchain>`); legacy
publications keep their bare-commit versions readable:

```text
/api/packages/ziran/generic/text/<commit>+<toolchain>/<key>.zx
/api/packages/ziran/generic/text/<commit>+<toolchain>/<key>.zx.d.ts
/api/packages/ziran/generic/text/<commit>+<toolchain>/bundle.tar
/api/packages/ziran/generic/text/<commit>+<toolchain>/manifest.json
```

Commit-addressed files are immutable: identical bytes re-upload cleanly,
different bytes refuse to overwrite. One build identity
(`<commit>+<toolchain>`) therefore holds exactly one manifest and one set
of bytes — a new compiler publishes a new build of the same module version
without new module commits, and old builds stay downloadable. The publisher
checks each artifact against the staged manifest before upload and again on
registry readback. After every file passes, publication writes one new
immutable generation of
`latest.json` to `/api/packages/<owner>/generic/zx-index/<generation>/latest.json`.
A generation maps each package in the namespace to its source commit, its
toolchain build and the manifest SHA-256. The cohort advances in one registry
write. Consumers keep a consistent snapshot for the duration of an update.

The publisher checks commit ancestry before it advances a package; a new
build of the version latest already names is the one allowed same-version
move. Concurrent publishers can only claim the same next generation once. A
publisher that observes a competing generation rechecks ancestry before
retrying, and an uncertain write is checked by reading back the exact
generation.

For projects under one registry owner, stage each changed package with
`zxpm.py build` and use `publish-group`. Include each dependent package that
changed its lock. The dry run checks the entire next owner index, including
the packages that keep their existing versions. The publication repeats that
check before every attempt to advance the index.

```sh
python3 tools/packages/zxpm.py publish-group --dry-run \
  --package ../../waozi/habits /path/to/staged/habits \
  --package ../../waozi/diary /path/to/staged/diary \
  --package ../../waozi/practice /path/to/staged/practice
```

Run the same command without `--dry-run` to upload, read back and advance the
group. Check the locks of affected projects against the other owners' current
indexes before advancing this owner.

The root package workflow also accepts a manual `package_group` on master.
`files` stages namespace, desktop and clipboard together. `process` stages the
command provider and its pinned Kanban CLI consumer. `explorer` combines both
sets in a single index update. `terminal` stages Terminal. Choose `desktop`
to publish all six packages for both apps in one index update. Each group
checks out its module sources, shared headers and contract fixtures at the
recorded root gitlinks. These groups use the same full-index dry run and
publication checks described above. Only select a group whose exact peers
are already present in the registry or included in that group. Pushes and
manual runs with `cohort` keep the full SDK workflow.

## Installing packages in an app

See [project dependencies](../../docs/packaging.md#project-dependencies) for
`ziran update`, `ziran install` and project-local package imports. The Python
tooling here builds, verifies and publishes registry artifacts.
When a package has `ziran.toml`, run `ziran install` before `zxpm build`. The
staged manifest records the installed commits from `ziran.lock`. Remove local
links before staging an artifact for publication.

For an installed package, point `--directory` at the directory containing its
`manifest.json`. This check also requires the extracted host and asset files.

```sh
python3 tools/packages/zxpm.py verify --directory "$installed_package" --ziran ./ziran
```

## CI workflow

### Module repositories (candidates)

`workflow/package.yml` is the one reusable template for every module
repository. Copy it to `.gitea/workflows/package.yml`, set `MODULE_DIR`,
and configure the `TAO_PACKAGE_TOKEN` secret (package read/write for the
`ziran` organization). The job runs on the `build-primary` runner label.
It starts only by hand, because the core's own workflow already builds every
module at its pin. It checks out the current `ziran/ziran` with submodules, checks the module out under `modules/`, runs the package
tooling contract fixtures, builds all entries against the checked-out
peer commits as a staged candidate, uploads
the staged packages as the `zx-candidate` artifact, and writes the
candidate provenance (core, module, toolchain and peer commits, marked
non-authoritative) into the job summary. It never publishes and never
moves a latest pointer: publication happens at the pinned root
integration.

`cohort.py render` writes that rendered file into every checked-out module
repository under `modules/`, and `cohort.py render --check` compares the
existing files against the current template, so a template change is one
re-render across the cohort. A run started by hand needs an online runner
that carries the `build-primary` label.

### Core repository (pinned cohort publisher)

`.gitea/workflows/package.yml` in `ziran/ziran` runs on each push to
`master`: it checks out the core with its submodules (the recorded module
cohort), installs the toolchain, runs the end-to-end fixtures, stages the
whole cohort with `cohort.py build`, and then publishes the pinned cohort
with `cohort.py publish`. The publish step validates that every root HEAD
gitlink matches a clean checked-out module commit and that every staged
manifest agrees with the cohort and the core toolchain, uploads and
byte-verifies every immutable artifact before publishing the owner’s next
index generation, verifies already-published builds byte for byte, and never
moves a pointer backwards except to a new build of the version it already
names. The immutable unit is one build: a compiler change publishes new
builds (`<commit>+<new toolchain>`) of every module whose bytes changed and
stays a no-op for unchanged ones. One index generation advances all
changed `latest` entries for the same package owner. When a change spans
owners, publish and verify the immutable versions for each owner before
advancing their indexes. A fresh update between those index writes can
report an exact dependency conflict and preserve the current installation.
An install from an existing lock still resolves its recorded immutable
versions. The job summary records the core and every module commit
(`cohort.py provenance --markdown`).

Bootstrapping the first live publication is a local decision: run
`cohort.py publish --dry-run` in a clean cohort checkout, review the
prediction, then run `cohort.py publish`.

### Cohort orchestrator

`tools/packages/cohort.py` (standard library only) drives the workspace:
`modules` enumerates the cohort from `.gitmodules` plus `zx-package.json`;
`render` and `render --check` manage the per-module workflow files;
`check` compares the rendered workflows with the local trees and the
files registered on the Gitea master branches; `build` builds every
module with the current core (`--jobs N` builds N at once), staging only; `publish`
publishes immutable versions for the pinned gitlink cohort
(`--dry-run` predicts uploads and pointer moves without writing);
`provenance` prints the core and module commits. The token is read the
same way `registry.py` reads it and is only ever sent as an authorization
header.

## End-to-end fixtures

```sh
python3 tools/packages/tests/e2e.py
```

The fixture runs the real workflow against an in-process registry: it
builds and publishes `bytes`, `text` and a host-only module, installs
them into a private SDK cache through `update`, checks the lock and
transitive resolution, and then proves the failure paths: tampered
bytes, truncated downloads, a poisoned `latest` pointer, and a latest
pointer moved by a concurrent publication must fail without installing
anything or disturbing a valid lock.
