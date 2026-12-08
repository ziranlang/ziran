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
`libX11` and `libsqlite3.so.0` (`Depends: libx11-6, libsqlite3-0`).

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

## C providers in the ZX package cache

`ziran pkg update` records the service name and published descriptor path as
`c_service` in `ziran-packages.lock`. A `service.json` at the package root
uses the package's directory alias, such as `mesh` for `ziran/mesh-module`.
A nested descriptor uses its parent directory name.

Linux, Android and web builds use the nearest lockfile to resolve C services
requested by the program. Each build verifies the package manifest and
bundled host files and rejects duplicate locked providers for the same name.
For a staged ZX image, pass `--sdk-from SOURCE` to find the lockfile from the
original application directory. The Android wrapper passes it automatically.

## Installed application services on Linux

`tools/install-app <application-directory> [artifact.zx]` publishes one numbered
revision into the local application registry. The `[app]` table in `ziran.toml`
identifies the app, API, sequence and service export source. Consumers use
`requestInstalledApp` from `modules/app/installed.ts` to resolve that revision at
each call. See the [app module](../modules/app/README.md) for the protocol.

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
