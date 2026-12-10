# Ziran architecture

The goal is one portable, typed module image that can execute independently of a
UI and compile to an ordinary native executable. This repository implements the
new compiler and runtime directly in C; its current app pipeline does not run
the legacy Ziran compiler or Kryon. TypeScript is the authoring
language. ZX is the runtime and linking boundary.

```
TypeScript / TSX
       |
C parser + type checker
       |
checked, supported constructs
       |
ZX modules: exports + functions + instructions + constants
       |                    |                      |
C module interpreter    generated C functions    browser interpreter
       |                    |                      |
optional UI host        system C compiler        optional DOM host
```

## Source ownership

Reusable SDK modules own their Git history and are pinned as submodules at
stable paths under `modules/`. The compiler, runtime and platform adapters
remain in the main repository. See
[module repositories](../modules/repositories.md) for the development workflow.

- `src/cli/`: command dispatch, project manifests, registry transport, build graph
  cache support and shared package/file utilities for the existing manifest workflow.
- `src/compiler/`: the C command driver, lexer, TS/TSX parser, structural type
  checker, source/binary module linker, instruction lowering, ZX encoder and native
  emitter. `memory.c` owns short-lived arena allocations; `modules.c` interns UTF-16
  strings through a hash table. No Node process runs during ZX or native compilation.
- `tools/web/`: optional browser host packaging. TypeScript transpiles host files
  here; app sources have already been checked and compiled to ZX in C.
- `src/zx/`: image encoding/decoding, tagged values, loading, execution, module
  exports, closures and memory collection. It has no dependency on UI layout,
  X11, SQLite, Node, or a JavaScript engine.
- `src/zx/ui/`: optional native adapter, split into host lifetime, node properties,
  reactive tree construction, text editing, control actions, pointer input and
  view updates. Its shared state and helper declarations stay in a private header.
- `src/ui/layout/`: node flow, box sizing, text, flex, controls, images, scene
  placement and overlays in separate C translation units. Internal metrics live
  in its private header; callers continue to use `bundle_layout_*`.
- `src/ui/`: UTF-8 editing, wrapped field layout and single-select popups. The X11 field painter lives
  in `src/platform/x11/text_field.c`; Android uses system EditText controls.
  Select state, navigation and popup painting are shared by both native hosts.
  `bounds.c` retains requested element measurements between layout passes;
  shared TSX modules use them for viewport-dependent layouts and virtual lists.
- `src/platform/`: platform rendering and browser execution/DOM host.
- `tools/pack/`, `tools/zi2web/` and `tools/zi2*.c`: existing scene-image compiler,
  converter and package utilities, retained while those callers migrate.
- `modules/`: generic libraries, UI components, protocol contracts and optional
  providers that any app can use.
- `apps/<owner>/`: specific products with their own releases. `apps/waozi/`
  groups Dew, Diary, Entity, Habits, Lumi and Practice. `apps/kryon/` holds
  generic Kryon applications, and `apps/harmony/` holds Harmony's builds of
  them.
- `examples/<name>/`: all sources belonging to a development example, including
  the former translation probe in `examples/i18n/`.
- `build/`: generated headers, generated C, browser JavaScript, module images
  and executable outputs. This directory is ignored by Git.

`tools/zi.c` has been replaced by focused files in `src/cli/`. Registry HTTP and
credentials are separate from manifest parsing and graph resolution. Moving
these files does not alter the project CLI's commands or registry protocol.

## Module boundary

`ZX02`, version 2, uses the same container for libraries, programs and UI entry
points. Every image contains a dependency-ordered module table, named exports
with type signatures, UTF-16 strings, functions and instructions. A program
entry or default UI export is optional. It is not a dump of UI state slots.

Binary resources have a MIME type and raw bytes in a separate table. Imported
PNG/WebP assets retain those bytes through standalone module linking and native
compilation. The core carries resources without decoding them. Decoders and
renderers belong to optional host modules; native builds without image resources
do not link the PNG/WebP renderer. Desktop text uses Pango/Cairo for system font
matching, Unicode shaping and glyph coverage. Labels, controls and input fields
share the same font layouts for measuring and painting, including letter spacing;
painting respects damage and overflow clips. This belongs to the optional desktop
UI host; the execution core does not link these libraries.

The SVG painter in `modules/graphics/cairo_x11.c` is a separate optional provider.
Native compilation links that provider only when the program constructs an SVG
element, including SVG from imported ZX modules. The general desktop UI runner
includes that painter; the core runner and native UIs without SVG do not.
Android paints the same geometry through its Canvas module; browsers create SVG
elements in their SVG namespace.

An export identifies a module-owned global slot. Function arguments, results,
locals and captured cells carry tagged values. Numbers are IEEE-754 doubles;
strings retain TypeScript's UTF-16 indexing and length. Argument tags and counts
are checked at the runtime boundary. Each loaded runtime owns its module state.
Arrays reuse capacity and grow geometrically on append, with allocation-size
overflow checks. Reserved slots are outside the visible length and GC traversal.

Compiling a library writes `name.zx` and `name.zx.d.ts`. Other sources may import
that image directly. The frontend checks the declaration and links the image's
modules and functions, rebasing their references. Public declarations expand
structural types so private source interfaces are not needed by consumers.

C hosts use `zx_initialize`, `zx_export` and `zx_call`. They can supply output,
clock, randomness, scalar data and document callbacks. Values retained across explicit collection must be held
in module globals, runtime roots, an active call frame or a `ZxRoots` scope.

`service("name")` from `ziran/host` binds an optional host callable through one
generic instruction. Requests and replies are strings; a missing provider returns
undefined. The core owns no provider registry, network stack or account logic.
The optional registry in `modules/host` owns per-runtime providers and cleanup.
`native("module.name")` from `ziran/host` binds a C function directly, without
string marshalling. The name's first segment selects `modules/<module>/native.json`,
which lists the C sources, pkg-config packages and the registration function
(`void register(ZxRuntime *, void *platform)`) that calls `zx_register_native`.
Natives use the `ZxNative` signature and the `zx_check_*` argument helpers in
`src/zx/runtime.h`. C objects cross the boundary as userdata: a pointer with a
`ZxClass` finalizer and a methods object, called as `value.method(...)` from
TypeScript. Top-level `sources` are compiled for Linux, Android and web.
The `native`, `android` and `web` sections can add target-specific C sources.
Native and Android `packages` are pkg-config names; web `packages` name
Emscripten ports (`--use-port`), such as `sqlite3`.
Native modules can name C dependencies under `dependencies`. The compiler
links their registered sources first and adds the module directories to the
search path for quoted C includes. A published package also pins its dependencies
in `zx-package.json` and declares its headers in `hosts.include`.
The browser build needs Emscripten (`emcc`, or the executable set in `EMCC`)
when the linked program references native functions. It links the selected
providers and the C value engine into one WebAssembly module per application.
Browser calls use scoped value handles with UTF-16 strings, arrays and records.
Copies of arrays and records preserve aliases, cycles and mutations during a
call. C modules can use userdata for shared state that spans calls.
Native closures and userdata stay in the C heap while their browser wrappers
are alive. Service calls go through the configured browser host.
Target builds select `modules/<name>/service.json` from bindings in the linked
image, including separately compiled libraries. Type-only imports add no
runtime dependency. Generated headers and JavaScript stay in build output.
`modules/http` supplies polled UTF-8 transfers with cancellation, timeouts and
byte limits through libcurl, Android's HTTP connection API or browser fetch.

## Native compilation

Native builds lower ZX instructions to C operations, calls and branches. The
system C compiler produces the executable. There is no instruction interpreter
in the native executable, no Node dependency and no runtime TypeScript parsing.
The portable C interpreter and generated native functions share C operation
bodies. The browser uses the same opcode schema and binary decoder.

The C emitter specializes known operands and register/string references before
invoking the C compiler. Variable argument and constructor lists become direct
value initializers; the shared instruction definitions also drive interpreter
gathering. Invalid register/string references fail during native emission.
Embedded ZX metadata and resources use fixed-width octal C string literals.
An explicit array size excludes the terminator. This replaces individual byte
initializer expressions and reduces C compiler work without changing the ZX
format or lowering the native optimization level.

The native compiler uses the host C compiler. Android builds use the Android NDK
and SDK through `android/build.sh`.

## UI boundary

A component returns a UI value. `signal(value)` is a normal object containing a
mutable `value` field. Each component call creates independent local state.
Intrinsic TSX attribute and child expressions become reactive bindings, read
when the host refreshes after a click or text input. Component props are ordinary values.
This binding behavior is a TSX extension; ordinary TypeScript variables keep
their normal value semantics.

The optional native adapter creates a temporary scene using existing layout,
accessibility and X11 code. Android hosts that same scene with Canvas and uses
the system EditText for keyboard input, selection, clipboard and IME composition.
The optional browser adapter creates DOM elements.
Headless modules import neither adapter.

Shared optional controls live under `src/ui`: `range_values` owns numeric
sanitization; `range` owns uncontrolled values, pointer/key calculations and
range painting. The ZX adapter
dispatches input and commit callbacks, while Android exposes the same model to
accessibility actions. The `mui/slider` module styles this intrinsic control.

CSS and text imports embed resource constants during compilation. Stylesheets
are delivered to the optional UI host. The native engine in `src/ui/css` groups
stylesheet parsing/cascade, selector matching, declaration tokenization and
property values separately. `src/zx/styles` converts optional UI properties to
inline declarations and selector attributes before computing the style. It does
not reapply those values after the cascade. Normal and important author rules,
inline declarations and inherited custom variables use that shared engine.
The optional `modules/mui` supplies app-independent theme tokens and interaction
styles, with cached native shadow masks. The independent `apps/waozi/lumi` owns shared
guide progression, rounded spotlight geometry, placement and controls; host apps
supply their own text, anchors and completion writes. Shared clock-picker policy and explicit
per-control state live in `modules/time` and `modules/ui`; the compiler has no
picker-specific cases. Wheel payloads and bubbling belong to the optional UI
adapter, with consumption before normal document/dialog/popover scrolling.
Pointer state and capture live in
`src/ui/pointer` and the UI adapter. None of these belong to headless ZX execution.
Native stylesheets are parsed once, with a bounded computed-style cache keyed
by exact selector ancestry, inherited metrics and interaction state. The X11 and
Android hosts retain offscreen pixels and repaint changed bounds, preserving
unchanged icons during column resizing. Android copies changed physical pixels
after rasterizing whole primitives to avoid clipping seams at fractional scales.
Expose events present the retained frame. The browser
image host likewise skips unchanged canvas crops. Native scene construction
still evaluates the complete view on updates; incremental reactive evaluation
is not implemented. Habits version comparisons are private local benchmarks.
Persistent scalar calls go through host
callbacks; `src/platform/posix/zx_data.c` connects the native UI to the shared
SQLite store, and the browser host uses local storage. These dependencies stay
outside core execution.

`modules/` contains portable application building blocks. JSON merging,
byte codecs, hashing, authenticated encryption, bounded integer formulas, local
calendar arithmetic and document interfaces are shared. Optional account/server
document scopes and durable outboxes also live in these modules; they add no core
instructions or network dependency. Habits record schemas, receipt ordering, schedules and
coin rules stay in the app. The POSIX document host atomically replaces UTF-8
files independently of SQLite or the UI. Neither portable modules nor generated
executables require a JavaScript engine for these features.
The optional crypto modules use portable byte arrays. Callers supply nonces and
own key storage. Mesh handles the signed transport and encrypted record exchange
shared by Habits, Practice and Diary. Each application owns its record schema,
account-scoped replica and durable outbox.

Installed application calls resolve the current provider through the host
registry. On Android, the content provider initializes the installed app's ZX
runtime on demand. That runtime owns the app's state. The Activity attaches a
window to it and may detach while the runtime continues to serve requests.
Only an explicit foreground operation opens the provider's Activity. Native
service bindings use the application context and consult the attached Activity
when a platform action requires a window.

An app can export `CamelCase(id)ServiceFrame(): boolean` to advance work that
its service accepted. The Android host runs it on the runtime thread after a
service request and keeps scheduling it while it returns true. The app stops
the callbacks by returning false after the work settles or is cancelled.
Window frame callbacks follow the Activity's visibility independently.

## Migration boundaries

The existing scene/package path emits `ZX01`/`ZXL1`. The checked module compiler
emits `ZX02`. They are explicitly distinct formats and do not silently substitute
for one another. Android packaging selects the matching host from the image's
format. Debian metadata packaging and existing application hooks
(`useState`, persistent `useData`, drag/drop) still use the scene path. They
have not been migrated to the checked module ABI.

The checked frontend currently supports the subset documented in
[typescript.md](typescript.md). It rejects unsupported constructs with source
locations. Existing applications must migrate scene-specific hooks to the
checked APIs; Habits now uses signals and the document store. Scalar data APIs
remain available for existing modules and its one-time prototype migration.

## Security source reviews

Each reviewed security module carries its own findings and source fingerprints.
The [source review index](security-audits.md) explains the coverage command and
links to the relevant NIST and NSA publications.
