# ZX packages

Every generic module repository in the `ziran` organization is a ZX
package. This directory holds the package tooling (`zxpm`), the reusable
CI workflow template, and the end-to-end fixtures. It is intentionally
separate from the compiler: `zxpm` drives the current `./ziran` launcher,
and the compiler keeps doing the actual source build.

The core repository is `ziran/tao`. Package repositories live as
`ziran/<module>` on the same Gitea host (`https://git.waozi.xyz`); the mesh,
crypto and oqs repositories keep their `-module` suffix
(`ziran/mesh-module`, `ziran/crypto-module`, `ziran/oqs-module`) while the
local checkout directories stay `mesh`, `crypto` and `oqs`.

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
  `.ts`/`.tsx` path; `kind` is `library` (default) or `app`. Each entry
  must produce at least one runtime function, so types-only files such as
  `types.ts` cannot be entries. Provider `web.ts` files named by
  `service.json` are host files, never entries.
- `dependencies` are peer packages: `"latest"` or a pinned full commit.
- `hosts` packs provider material: with `service`, `service.json` plus
  every file it references (native/Android sources, Java files, the web
  provider). `native` packs `native.json` and its platform C sources.
  `include` adds extra files and directories, such as provider headers.
  Host-only modules (for example `ziran/host`) use `entries: {}` with `include`.
- `assets` packs UI files and CSS the compiler does not embed.

`entries` may be empty only when `hosts` or `assets` contribute files.

## Building

```sh
python3 tools/packages/zxpm.py build --root modules/text
```

The compiler launcher resolves as `--ziran`, then `ZIRAN_BIN`, then the
nearest `./ziran` above the package root, so in-tree modules use the
current core checkout automatically. Each entry is built with
`./ziran build <source> -o <key>.zx`, inspected with `./ziran inspect`, and
its exact API record is stored. Peer dependencies resolve to exact
commits: a sibling checkout that matches the pin wins, otherwise a
`latest` dependency resolves through the registry's published manifest.

The staging directory `build/packages/<commit>/` receives one
`manifest.json`, one `<key>.zx` and `<key>.zx.d.ts` per entry, and a
deterministic `bundle.tar` with the host and asset files. Every file is
hashed with SHA-256. Builds record any uncommitted package or Tao toolchain
sources in the manifest. Publishing requires a build from committed sources.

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

```sh
ZIRAN_GITEA_TOKEN=... python3 tools/packages/zxpm.py publish --root modules/text
```

Publishing requires a clean tree whose `HEAD` equals the staged commit.
The build also records whether the compiler inputs or any declared sibling
dependency contained uncommitted changes. Publication refuses those builds.
Files upload to the Gitea generic registry under package `ziran/<module>`
with the full commit as the version:

```text
/api/packages/ziran/generic/text/<commit>/<key>.zx
/api/packages/ziran/generic/text/<commit>/<key>.zx.d.ts
/api/packages/ziran/generic/text/<commit>/bundle.tar
/api/packages/ziran/generic/text/<commit>/manifest.json
```

Commit-addressed files are immutable: identical bytes re-upload cleanly,
different bytes refuse to overwrite. The publisher checks each artifact
against the staged manifest before upload and again on registry readback.
After every file passes, that manifest becomes `latest.json`
on the repository's dedicated `zx-packages` Git branch, written through
the repository contents API with the recorded blob sha as a
precondition. Each publication is therefore one atomic server-side Git
commit: concurrent publishers either write the same manifest or fail
cleanly, and a failed build, upload or pointer commit never moves
`latest`.

The pointer only moves forward. Before writing, the current pointer is
compared against the staged commit with `git merge-base --is-ancestor`
in the module checkout: a delayed CI job or a stale checkout that tries
to republish an older revision is refused, and the pointer keeps
naming the newer commit.

## Updating and locking

```sh
python3 tools/packages/zxpm.py update --name ziran/text --name ziran/mesh-module
```

The command fetches each package's published manifest, validates it
completely, installs it atomically, and records the exact resolution:

- structure check: format, package name, full commit, `ziran/tao`
  toolchain identity, entry names and kinds;
- hash check: every image, interface and `bundle.tar` is downloaded and
  compared against its manifest SHA-256, and every bundle member must
  match the recorded host/asset hashes exactly;
- API check: each image is inspected with the current `./ziran` and its
  API record must equal the manifest record.

Any truncation, tampering, missing file or API drift fails the whole
update before anything installs; there is no fallback to source builds.

Validated packages install under the SDK cache,
`${ZIRAN_SDK_HOME:-~/.cache/ziran/sdk}/<owner>/<package>/<commit>/`, as a
complete tree: `manifest.json`, the images and interfaces at the root,
and the bundle members (`service.json`, provider sources, assets) at their
repository-relative paths. Installation stages into a temporary
directory and renames it into place; an existing tree is reused only when
it still hashes correctly.

Dependencies update transitively with a visited `(name, commit)` set, so
peer cycles such as `bytes <-> text` resolve once per revision. Each
dependency manifest is fetched at the exact commit its parent recorded.
A pinned dependency never rewinds a deliberate resolution: when a pinned
parent still records an older revision of a package this update already
resolved (typically after a `--latest` move), the whole update fails
with a dependency conflict until the dependent is republished against
the new revision — the CI workflow does that on every module push.

The consumer's lock file (`ziran-packages.lock`, override with `--lock`)
records, per package: the pinned commit, the manifest hash, the local
directory alias (the slug without `-module`: `mesh-module` installs as
`mesh`), the toolchain identity, entry files and hashes, host/asset file
hashes, and each dependency's resolved commit. A later `update` honors
the lock and installs exactly the locked revisions; pass `--latest` to
re-resolve deliberately.

```json
{
  "format": 1,
  "packages": {
    "ziran/text": {
      "commit": "<40 hex>",
      "manifest_sha256": "<64 hex>",
      "dir": "text",
      "toolchain": { "repository": "ziran/tao", "commit": "<40 hex>" },
      "entries": {
        "utf8": {
          "file": "utf8.zx",
          "sha256": "<64 hex>",
          "interface": "utf8.zx.d.ts",
          "interface_sha256": "<64 hex>"
        }
      },
      "dependencies": {
        "ziran/bytes": { "commit": "<40 hex>", "source": "sibling:bytes" }
      }
    }
  }
}
```

An explicit consumer import `@ziran/text/utf8` resolves to
`<cache>/ziran/text/<lock commit>/utf8.zx` with `utf8.zx.d.ts` beside it.
The compiler links a locked native module from its verified SDK bundle.
Portable C services use the same lock. A platform service can opt in with
`hosts.link_service: true` when its shipped descriptor and sources are ready
for SDK consumers. The compiler checks the provider manifest, source paths
and hashes before generation. Missing files in the selected package fail the
build. Platform dependencies such as development libraries must be present
for the selected target.

## Verifying

```sh
python3 tools/packages/zxpm.py verify --directory ~/.cache/ziran/sdk/ziran/text/<commit>
```

Re-checks an installed tree (or any staged build directory) offline:
manifest hashes, bundle members and image APIs.

## CI workflow

### Module repositories (candidates)

`workflow/package.yml` is the one reusable template for every module
repository. Copy it to `.gitea/workflows/package.yml`, set `MODULE_DIR`,
and configure the `TAO_PACKAGE_TOKEN` secret (package read/write for the
`ziran` organization). The job runs on the `build-primary` runner label.
On each push to `master` it checks out the current `ziran/tao` with
submodules, checks the module out under `modules/`, runs the package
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
re-render across the cohort. Registering a workflow does not run it: a
push to a module repository runs it only while an online runner carries
the `build-primary` label.

### Core repository (pinned cohort publisher)

`.gitea/workflows/package.yml` in `ziran/tao` runs on each push to
`master`: it checks out the core with its submodules (the recorded module
cohort), installs the toolchain, runs the end-to-end fixtures, stages the
whole cohort with `cohort.py build`, and then publishes the pinned cohort
with `cohort.py publish`. The publish step validates that every root HEAD
gitlink matches a clean checked-out module commit and that every staged
manifest agrees with the cohort and the core toolchain, uploads and
byte-verifies every immutable artifact before moving any latest pointer
(dependencies first), reuses an already-published cohort instead of
replacing bytes, and never moves a pointer backwards. A disagreement
names the exact stale peer commit and requires a new module version. The
job summary records the core and every module commit
(`cohort.py provenance --markdown`).

A module version is keyed by its commit and records the toolchain and exact
peer commits used to build it. An existing publication can be reused after a
Tao update when the original toolchain is in Tao's history and the dependency
pins and artifact bytes still match. Each `latest` advances atomically in its
own repository. A resolver follows the exact peer versions in the manifests,
including during a partial cohort update.

Bootstrapping the first live publication is a local decision: run
`cohort.py publish --dry-run` in a clean cohort checkout, review the
prediction, then run `cohort.py publish`.

### Cohort orchestrator

`tools/packages/cohort.py` (standard library only) drives the workspace:
`modules` enumerates the cohort from `.gitmodules` plus `zx-package.json`;
`render` and `render --check` manage the per-module workflow files;
`check` compares the rendered workflows with the local trees and the
files registered on the Gitea master branches; `build` builds every
module sequentially with the current core, staging only; `publish`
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
