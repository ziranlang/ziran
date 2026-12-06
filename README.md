# Ziran

A tiny app runtime. Apps are written as **TSX-style modules** and compiled by
`tools/pack` into **Ziran bundles**. Styling is compile-time CSS resolved by
the packer. Sources without a `<window>` are headless scripts that still bundle.
Compiled images (apps and libraries) use the ZX `.zx` container; the header
magic and version identify the image kind and format. The C runtime lays out and paints a node tree over
X11 or Android, exposes a virtual Android accessibility tree, and runs script
bundles without a display.

## Layout

- `src/` — runtime
  - `app.h` — paint scene types
  - `elements.h` — shared element registry (tags, kinds, defaults)
  - `bundle_format.h` — shared bundle constants, flags, opcodes, limits
  - `bundle_internal.h` — runtime scene/module types
  - `bundle.c` — bundle loader and event loop
  - `layout.c` — block layout, text wrapping, paint-scene generation
  - `vm.c` — handler bytecode VM
  - `main.c` — CLI (bundle only)
  - `accessibility.c/h` — virtual accessibility tree and ARIA semantics
  - `platform.h` / `platform/x11/` — X11 backend, font/color caches, text measurement
  - `platform/android/` — activity backend, renderer and Android accessibility bridge
  - `platform/posix/` — shared POSIX helpers
- `tools/pack/pack.c` — TSX parser and bundle emitter
- `tools/pack/dump.c` — bundle dumper
- `tools/zi2web/` — standalone `.zx` to HTML/CSS/JavaScript converter
- `tools/zi2apk.c`, `tools/zi2deb.c` — package builders (C)
- `tools/zi.c` — manifest graph builder, registry client and Android asset stager (C)
- `android/` — manifest and APK build script
- `modules/` — premade reusable modules and widgets (`counter`, `math`);
  apps import them by registry id with no extension (`ziran/counter`,
  `ziran/math`). `ziran/math` exports `twice`, `abs`, `sign`, `min`, `max`,
  `clamp`, `pow`, `gcd`, `lcm`, `isqrt`, `div_ceil` and `lerp`
- `examples/` — `hello.tsx`, `counter.tsx`, `elements.tsx`, `two-counters/`
  (embeds two instances of the premade counter with one shared library image)
- `apps/` — local untracked apps (currently `habits/`)
- `bench/` — no-X bundle/click benchmark
- `types/ziran.d.ts`, `tsconfig.json` — editor declarations
- `docs/syntax.md`, `docs/bundle.md` — specs
- `build/` — binaries and bundles

## Build

    make
    make bundle
    make bench
    make android

`make bench` builds and runs the no-X counter benchmark; results and the local
Ziran/Kryon comparison are in `bench/README.md`.

## Run

    build/app-x11 build/counter.zx

Or use the menu, which packs any source and runs the bundle:

    ./run.sh

Edits to a source in the menu path re-pack it; the runtime reloads the bundle
in place and preserves state slots.

Run the local habits app with auto-repack:

    ./run-habits.sh

## Modules and registry

`modules/` holds premade widgets shared by every app. A manifest (`ziran.toml`)
maps registry IDs to sources, and the native `zi` tool compiles and runs the graph:

    make zi
    build/zi build examples/two-counters/ziran.toml
    build/zi run examples/two-counters/ziran.toml --data-root data

Module IDs map to Gitea generic packages (`ziran/counter`, `ziran/math`).
Imports are extension-less; the compiler records a wildcard import and
the kind is resolved from the manifest, the file header or the registry. `[modules]` entries without a `source` resolve from the
registry (pin a `version`, default latest). `publish` uploads every entry
that has a local source; the root app is never published:

    build/zi publish examples/two-counters/ziran.toml --version 0.2.0
    build/zi fetch ziran/counter

Registry access uses `ZIRAN_GITEA_TOKEN`, a package-scoped token in
`~/.config/ziran/registry-token`, or stored Git credentials (read-only).

## Web conversion

Build the standalone converter and convert a compiled bundle:

    make zi2web bundle
    build/zi2web build/counter.zx -o build/web

Serve `build/web` over HTTP. The converter consumes the shared v3 semantic/text
records plus the embedded app metadata and images, and emits a metadata-rich
page (Open Graph/Twitter cards, favicon, web app manifest) with a small browser
runtime for state and events. See [docs/zi2web.md](docs/zi2web.md) for output and
architecture.

## Packaging

App metadata (`export const ziran = { ... }`) drives platform packaging:

    make pkg                          # build build/zi2apk and build/zi2deb
    build/zi2apk build/counter.zx   # debug-signed installable APK
    build/zi2deb build/counter.zx   # Debian archive with native runtime

Both build packages from the compiled bundle; neither installs them. See
[docs/packaging.md](docs/packaging.md) for required metadata, identity
mapping and output defaults.

## Android

The Android launcher package is `org.ziranlang.app` for the bundled demo and
the activity class is `com.ziran.app.MainActivity`, with software RGBA rendering
and an embedded 8x8 bitmap font. The bundle is read from the APK asset
`app.zx`; hot reload is desktop-only. Both `armeabi-v7a` and `arm64-v8a`
libraries are built. The activity publishes a virtual accessibility tree with
names, roles, values, bounds, state, focus and click actions, and emits
change notifications when state or layout changes.

    make android          # build android/build/ziran.apk
    make android-install  # install on the attached adb device
    make android-run      # install and launch

Set `ANDROID_SERIAL` when more than one device is attached. Pass a different
example with `./android/build.sh build examples/hello.tsx`.

Graph apps package the root image as `app.zx` plus every module
under `assets/modules/` (module ids are read from the images):

    ./android/build.sh examples/two-counters/ziran.toml

## Elements and layout

`src/elements.h` is the single element registry shared by the packer and the
runtime. It covers the HTML tag set (div, p, headings, span, button, links,
lists, tables, form controls, media, semantic blocks, and inline tags) with a
kind and default margin/padding/font size per tag. Native paint flattens text
for compact drawing, while v3 records preserve inline elements, source-order
text, ARIA metadata and relationships for accessibility and conversion.

Attributes: `margin`, `padding`, `width`, `height`, `bg`, `color`,
`font-size`, `className`, `style`, `onClick`, `value` (input). Layout is
block flow or flex (`display: flex`, direction, gap, justify, align, grow)
with margins/padding, auto or fixed width/height, word-wrapped text, and
border/radius painting. `tr` rows lay children horizontally with equal widths
(basic tables). `img` and form controls render as placeholder boxes; they are
not decoded or editable.

Styling is compile-time CSS: side-effect imports (`import "./x.css"`) are
resolved by the packer — tag/class/id/descendant selectors, `:root`
variables with `var()`, and the property list in `docs/syntax.md`. Only
final values ship in the bundle's deduplicated style table; the runtime
never sees CSS.

Sources without a `<window>` are scripts: they export `main`, run once
headless with `print()` output, and exit (`examples/sum.ts`).

Not yet: grid, real image decoding, editable inputs, table spans/borders,
scrolling. Types are skipped by the packer, not checked; VS Code checks them
via `tsconfig.json` and `types/ziran.d.ts`.
