# Packaging

Ziran bundles are self-describing: format v3 embeds the application identity,
metadata and icon/social images next to the app (see
[bundle.md](bundle.md) and [syntax.md](syntax.md)). The packaging tools are
native C programs in `tools/`, built by `make pkg` on the same shared
bundle reader as the runtime, and read a compiled `.zx` image only — pack
first, then package:

    make bundle                      # pack examples/counter.tsx
    make pkg                         # build build/zi2apk and build/zi2deb
    build/zi2apk build/counter.zx  # debug APK
    build/zi2deb build/counter.zx  # Debian archive

## Metadata requirements

Application metadata is written in the app source as `export const ziran = { ... }`
(see the *App metadata* section in [syntax.md](syntax.md)). Both tools require:

- `id`: an app name such as `counter` (an optional registry namespace is
  accepted); its app-name segment is the source of the Android/Debian/launcher
  identities.
- `name`, `version`, `description`.
- `icon`: a source-relative PNG, JPEG or WebP file embedded as an asset.

`zi2deb` additionally requires `author` in `Name <address@example.invalid>`
form and a `categories` list containing one Debian/desktop section
(`Utility`, `Development`, `Game`, `Education`, `Network`, `Graphics`,
`Office`, `AudioVideo`, `System`). Optional keys used by packaging:
`homepage`, `repository`, `license` (Debian copyright, default `unknown`).

Bundle limits: at most 512 KiB total, one `icon` plus one `social.og.image`
asset of at most 192 KiB each (image magic is validated), and 64 metadata
keys with 64-byte keys and 256-byte values.

## zi2apk

`build/zi2apk <bundle> [-o out.apk]` wraps `android/build.sh` and needs the
Android SDK/NDK plus `aapt2`, `zipalign` and `apksigner` on `PATH`. It
generates the manifest and resources from metadata:

- Application ID `org.ziranlang.<app>` — Ziran's reverse-domain namespace from
  `https://ziran-lang.org/`; the domain hyphen is omitted because Android IDs
  use Java-package segments (`counter` becomes `org.ziranlang.counter`).
- `versionCode` `major*1000000 + minor*1000 + patch`; `version` must be a
  numeric semantic version.
- Launcher label `name`, launcher icon from the embedded `icon` asset,
  `minSdkVersion` 21, `targetSdkVersion` 35.

The APK is debug-signed with `~/.android/debug.keystore` (created on first
use), then checked with `aapt2 dump badging` for the expected package, label
and icon. The default output is `build/ziran-<app>.apk`. zi2apk builds but
does **not** install; install the result with `adb install`.

## zi2deb

`build/zi2deb <bundle> [-o out.deb]` builds a Debian archive containing the
current native runtime and the bundle. It needs `cc`, `make`, `dpkg-deb` and
the system SQLite shared library; the runtime links against system
`libX11`, `libXrandr` and `libsqlite3.so.0`
(`Depends: libx11-6, libxrandr2, libsqlite3-0`).

- Package name `ziran-<app>` (lowercased, sanitized); launcher command
  `ziran-<app>`; version mapped to Debian policy (`-suffix` becomes `~suffix`).
- Installed files: `/usr/lib/ziran/bin/ziran-runtime`,
  `/usr/share/ziran/apps/<app>.zx`, `/usr/bin/<launcher>`,
  a desktop entry, `/usr/share/pixmaps` icon and a machine-readable
  `copyright` (upstream name, source, license).

The archive is built with `dpkg-deb --build --root-owner-group` and verified
with `dpkg-deb --info` / `--contents`. The default output is
`build/ziran-<app>.deb`. zi2deb builds but does **not** install; install the
result with `apt install ./build/ziran-<app>.deb` or `dpkg -i`.

## Project dependencies

Add `[dependencies]` to the project's `ziran.toml`. The table maps published
names to `latest` or an exact 40-character Git commit from the registry.

```toml
[dependencies]
"ziran/mui" = "latest"
"ziran/i18n" = "7d8816d636f35eaf903d95f0052de232c8756167"
```

Run `ziran update` from the app directory. It takes one snapshot of the
registry’s latest index per package owner. Each index entry names an
exact commit and the SHA-256 of that commit’s manifest. Published packages
specify exact transitive commits.
If two packages request incompatible commits of the same module, update
reports the conflict and preserves the previous installation.

When a module changes its package name, pass `--retire-latest OWNER/OLD-NAME`
to `tools/packages/cohort.py publish` for the cohort with the new name. The
same latest index generation adds the new package and removes the old entry.
Existing lockfiles can still install their exact old versions. Use `--dry-run`
to check the current cohort and see the planned retirement.

Commit `ziran.toml` and `ziran.lock`. The project's `.gitignore` should contain
these entries.

```gitignore
/modules/
/ziran.local.toml
```

Run `ziran install` after cloning or changing branches. CI should run the same
command before compilation. Ziran downloads the exact locked revisions and
checks each manifest, ZX image, declaration, host file and asset with SHA-256
before replacing `modules/`. Each package installs at `modules/OWNER/NAME`, such
as `modules/ziran/kanban` next to `modules/kryon/kanban`, so packages from
different owners never share a folder. A `modules/` installed with another
layout reads as out of date until `ziran install` replaces it. Build and run use
the installed files offline.
Downloads stage under the project’s external cache in
`${XDG_CACHE_HOME:-$HOME/.cache}/ziran/projects/`.
The package commands need `curl` and `tar`. For private packages, set
`ZIRAN_GITEA_TOKEN` or put a read token in
`${XDG_CONFIG_HOME:-$HOME/.config}/ziran/package-token`.

Import core UI bindings and host calls such as `focus`, `KeyEvent`, `service`
and `native` from `ziran`. The `ziran/ui` and `ziran/host` names identify
published packages. Use an explicit entry such as `ziran/ui/popover` if a
package has no default entry.

Import a published entry as `ziran/mui/checkbox`. A package name by itself
selects its `index` entry, an entry named after the package slug, or its only
entry. A published resource keeps its path and extension, for example
`import "ziran/mui/foundation.css"`. A published type source can be imported
with `import type`. TypeScript tooling can map the same specifiers in
`tsconfig.json` with one entry per package owner, such as
`"paths": { "ziran/*": ["./modules/ziran/*.zx.d.ts", "./modules/ziran/*"] }`.

## Local module development

Run `ziran link ziran/mui /path/to/ziran/modules/mui` to use an unpublished
checkout locally. Links live in `[links]` in `ziran.local.toml`, and build and
run print each active link. If the package already has a published lock entry,
`ziran unlink ziran/mui` resumes using that revision.

For a package that has yet to be published, declare it as `latest` in
`[dependencies]`, then link its checkout. Ziran reads its `zx-package.json`,
resolves its dependencies and marks the package as local in `ziran.lock`.
`ziran install` rejects locks with local entries. Before committing a lock,
unlink the package and run `ziran update` after publication. If you change a
linked package's dependencies, run `ziran update` while the link is active.

## C providers in packages

Linux, Android and web builds resolve C providers from the project lock.
The compiler verifies the provider descriptor and its bundled host files.
Publish reusable app entries and their host providers through the app’s
Gitea namespace. Installed application services use their public app IDs.
For a prebuilt ZX image outside the project, pass `--sdk-from SOURCE` to
locate the original project's lock. The Android wrapper supplies this path
when it builds from application source.

Use `[entries.android]` in `ziran.toml` to select an Android-only service
descriptor from an installed dependency. The path starts with `owner/package`.
The compiler verifies the descriptor and its sources against the package lock.
Other targets leave this service unavailable.

```toml
[entries.android]
"alarms" = "ziran/host/alarms/service.json"
```

Android C providers can declare NDK system libraries by name in the `android`
block of a native or service descriptor. For example, `"libraries": ["z"]`
links `libz.so` for each selected ABI. Providers with a nested `load` block
can declare `libraries` there. Dependency names for `pkg-config` go in
`packages`.

## App-owned host services

An app that provides its own host service declares it under `[services]`.
Each entry names the service and the provider folder inside the project that
holds its `service.json`, in the same descriptor format as a module provider:

```toml
[services]
dew-host = "host/dew-host"
```

The compiler checks every declaration when it reads the project: a provider
folder outside the project or without `service.json` is an error. A service
the program binds must come from a declaration or from an installed package
provider, and naming it in both places is an error. Provider sources can
include headers from the installed packages by owner and name, such as
`"ziran/host/services.h"`.

A JavaScript `web` provider can list native module names in `webNatives`.
The browser build resolves them through the project's native package providers
and links their WebAssembly code. While handling a request, the provider can
look up a registered function with `host.native(name)`, using the `host`
argument passed to its `prepare` function.

A `web` provider can instead be C that runs in the app's WebAssembly:
`"web": {"sources": [...], "adapter": "adapter.js", "register": "name"}`.
The browser build compiles the sources with the app's native module and
links the adapter as an Emscripten JavaScript library for the browser calls
the C makes. The `register` function runs when natives register and calls
`zx_web_register_service(name, call, dispose, state)` from
`platform/web/service.h`. `call` receives the request's length, or a
negative length when the request is not a string, and reads only the UTF-16
units it needs with `zx_web_request_units`. Text it keeps, such as document
contents, stays a JavaScript string held by handle: `zx_web_text_slice` and
`zx_web_text_parse` make handles from parts of the request without copying
them into WebAssembly, and the adapter reads and creates handles with
`Module.zxTextGet` and `Module.zxTextNew`. Every handle is released with
`zx_web_text_release`, and the table refuses to grow past about a million
live handles. A reply is either units the service owns until its next call,
returned with their length, or a list of handle parts set with
`zx_web_reply_texts`, each raw, JSON-quoted or a number. `dispose`, when it is
not `NULL`, runs once, when the app disposes the service or the page unloads.

## Build entries

`[entries]` names the programs a project builds. Each key is an output name,
each value a source path inside the project. `ziran build PROJECT_FOLDER`
builds every entry into the project's flat `build/` folder as `NAME.zx`, or
`NAME` and `NAME-web` with `--target native` and `--target web`:

```toml
[entries]
workbook = "src/app.tsx"
cell = "src/cell.ts"
```

Keys in `ziran.toml` tables may be bare (letters, digits, `_` and `-`) or
quoted; package names contain `/` and stay quoted.

## Installed application services on Linux

`tools/install-app <application-directory> [artifact.zx]` publishes one numbered
revision into the local application registry. The `[app]` table in `ziran.toml`
identifies the app, API, sequence and service export source. Consumers use
`requestInstalledApp` from `modules/app/installed.ts` to resolve that revision at
each call. See the [app module](../modules/app/README.md) for the protocol.

For `ui = true`, the installer builds the native UI from the same checked
image and records the executable digest. `tools/open-app <id>` opens that
revision. While its window is open, requests go to the running process. A
background request to a closed window starts the same installed executable
without a display. That invocation reserves the same per-revision socket
address until its runtime closes, which serializes service activation for
that revision. The runtime verifies the provider's identity and finishes
accepted storage writes before releasing the address. Calls that require a
foreground window use the live UI.

When an app needs its own native host services, the same manifest can select a
prebuilt `service` executable with a path relative to the application directory.
The installer stages the portable image and the Linux ELF in the same revision
and records both SHA-256 digests. A change to either artifact requires a new
sequence. Consumers verify the recorded digests and query the executable with
`api` before forwarding a request. Only the owning app supplies the executable.

The executable runs as the current user and inherits the current environment.
It reads a single UTF-8 request from stdin to EOF and writes one UTF-8 reply to
stdout, optionally followed by a final newline. `api` returns a JSON object with
the installed `id` and integer `api`. Use stderr for diagnostics. Requests and
replies are limited to 1 MiB and each invocation has a 15-second deadline.
