# tao

A tiny app runtime. Apps are written as **TSX-style modules** and compiled by
`tools/pack` into **tao bundles**. Styling is compile-time CSS resolved by
the packer. Sources without a `<window>` are headless scripts that still
bundle to `.tao`. The C runtime lays out and paints a node tree over X11 or
Android NativeActivity, and runs script bundles without a display.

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
  - `platform.h` / `platform/x11.c` — X11 backend, font/color caches, text measurement
  - `platform/android.c`, `main_android.c` — NativeActivity backend and asset loader
- `tools/pack/pack.c` — TSX parser and bundle emitter
- `tools/pack/dump.c` — bundle dumper
- `tools/tao2web/` — standalone `.tao` to HTML/CSS/JavaScript converter
- `android/` — manifest and APK build script
- `examples/` — `hello.tsx`, `counter.tsx`, `elements.tsx`
- `apps/` — local untracked apps (currently `habits/`)
- `bench/` — no-X bundle/click benchmark
- `types/tao.d.ts`, `tsconfig.json` — editor declarations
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

    build/app-x11 build/counter.tao

Or use the menu, which packs any source and runs the bundle:

    ./run.sh

Edits to a source in the menu path re-pack it; the runtime reloads the bundle
in place and preserves state slots.

Run the local habits app with auto-repack:

    ./run-habits.sh

## Web conversion

Build the standalone converter and convert a compiled bundle:

    make tao2web bundle
    build/tao2web build/counter.tao -o build/web

Serve `build/web` over HTTP. The initial content is emitted as HTML; a small
browser runtime attaches state and events to existing DOM nodes when needed.
See [docs/web.md](docs/web.md) for output, architecture and the v1 format's
semantic limitations.

## Android

The Android backend is a NativeActivity with software RGBA rendering and an
embedded 8x8 bitmap font. The bundle is read from the APK asset `app.tao`;
hot reload is desktop-only. Both `armeabi-v7a` and `arm64-v8a` libraries are
built.

    make android          # build android/build/tao.apk
    make android-install  # install on the attached adb device
    make android-run      # install and launch

Set `ANDROID_SERIAL` when more than one device is attached. Pass a different
example with `./android/build.sh build examples/hello.tsx`.

## Elements and layout

`src/elements.h` is the single element registry shared by the packer and the
runtime. It covers the HTML tag set (div, p, headings, span, button, links,
lists, tables, form controls, media, semantic blocks, and inline tags) with a
kind and default margin/padding/font size per tag. Inline tags are flattened
into their block's text.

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
via `tsconfig.json` and `types/tao.d.ts`.
