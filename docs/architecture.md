# Ziran architecture

All languages share one linker. Run the program in memory or save a
[ZX image](zx/image.md) for [packaging](packaging.md).

ZX01 is the sole current standard. The specification evolves with its checked
readers; it is not a frozen compatibility promise. Source-language semantics
belong above the portable image boundary, and platform I/O belongs in explicit
providers. These boundaries are being extracted within this repository.

The required endpoint is zero source-language policy in the runtime, including
its headers, standalone archive, native/AOT helpers and browser execution paths.
Frontends and portable compatibility modules own coercion, prototype rules,
language Math APIs, array exotics, defaults and errors. Shared C99 cores own
numeric calculations with language-independent inputs; providers own host I/O.
Moving policy between runtime files or into a host callback does not satisfy
that boundary.

<img src="ziran-architecture.svg" width="540" alt="Ziran links the app and its modules into one .zx image to run directly or package for the native host, Windows, WebAssembly or Android.">

## Native compilation

<img src="native-build.svg" width="540" alt="emit-native writes LLVM IR. Clang compiles it to an object that links with the ZX runtime and providers to produce an executable.">

```sh
./ziran build examples/greetings/main.ts -o build/greetings.zx
./ziran build build/greetings.zx --target native -o build/greetings
build/greetings
```

To inspect the LLVM IR, pass a saved image or read it from standard input.

```sh
./ziran emit-native build/greetings.zx -o /tmp/greetings.ll
./ziran emit-native - < build/greetings.zx > /tmp/from-stdin.ll
```

- **Toolchain.** `ZIRAN_CLANG` selects Clang with opaque pointer support.
  `CC` builds the runtime and links the executable. Android uses NDK Clang.
  See [Windows toolchains](windows.md) for cross-compilation.
- **Embedding.** Full IR includes the image. For a host that loads it separately,
  use `emit-native --functions-only`. Compile the IR with Clang. Link the object
  with `src/zx/compiled.c`, the runtime and providers built with `-DZIRAN_NATIVE`.
  Load the same image and call `zx_native_bind` before initialization.
- **Profiles.** By default, the compiler emits every linked function.
  `ZIRAN_NATIVE_PROFILE` selects functions by call count and must match the image hash.
  The ZX interpreter runs the remaining functions and dynamically loaded code.
  `ziran run` picks them itself: after a second of computing it compiles the busiest
  functions in the background, eight at a time, and uses them at once. When nothing new is
  busy it makes one library of them all, which the native cache keeps for later runs.
  Shorter launches add up in a record beside that library. After a second of them it
  compiles every function they used, and the launches after that start with the result.
  See [LLVM lowering and measurements](https://git.waozi.xyz/ziran/ziran/src/commit/7c5b86ce5646ad1fbc3b78398fa9d0ad442c2233/plans/zx01/llvm.md).

### Functions compiled for the browser

The browser engine interprets ZX. When a web build compiles its engine with Emscripten
anyway, it also compiles the functions named in `compiled-functions.txt` and links them
in. A package lists its own functions beside `zx-package.json`, an app beside its
`ziran.toml`. All other functions are interpreted, so the list only changes speed and
download size, never what a program does. When tasks can suspend, the resumable engine
interprets both lists so waiting tasks can release the C stack. Host services that
require Asyncify already preserve the stack and can still link listed functions.
Editor previews interpret everything.

Record the file by using the program once:

```sh
python3 tools/compiled-functions.py main.lua
python3 tools/compiled-functions.py main.lua --package ziran/lua modules/lua --add
```

The command runs the program and, when it ends, writes the functions that did 99 % of the
work. `--share` changes that figure, `--add` keeps the functions already listed. If a
listed function no longer exists, the build names it and goes on; record the file again.

## Source ownership

| Path | Owns |
| --- | --- |
| `src/compiler/` | Language parsers and lowering, type checking, linking, ZX encoding and build commands |
| `src/compiler/codegen/native/llvm.c` | Direct lowering from ZX instructions to LLVM IR |
| `src/compiler/codegen/encode.h`, `src/compiler/codegen/zx01.c` | Compiler-only encoding interface and ZX01 graph emission |
| `src/zx/wire.h` | Shared C99 wire declarations and neutral memory schema |
| `src/zx/ops01.h`, `src/zx/read01.h` | Remaining execution metadata and checked runtime reader |
| `src/zx/compiled.c` | Shared operations for native code |
| `src/zx/compiled_main.c` | Standalone executable startup |
| `src/zx/` | Image loading, values, execution, exports, closures and garbage collection |
| `src/platform/image.h`, `src/platform/image_file.h` | Host file API, mapping, launch digest checks and mapped-image release |
| `src/zx/ui/` | Optional UI host, reactive trees, controls and input |
| `src/ui/` | Layout, text editing, CSS and accessibility |
| `src/platform/` | X11, Android and browser hosts |
| `tools/web/` | Browser packaging |
| `modules/` | pinned generic SDK modules with their own Git history |
| `../<owner>/<app>/` | Separate product repositories alongside the Ziran checkout |
| `examples/<name>/` | self-contained development examples |
| `build/` | final tools, images, packages and executables |

## ZX images

- `ZX01` stores typed blocks, named exports, explicit imports and resources.
  The loader accepts only the current ZX format and verifies each image once,
  at install or first launch; a later launch whose recorded digest matches
  maps the image and decodes each function on its first call.
- Numbers are IEEE-754 doubles; strings keep TypeScript's UTF-16 indexing.
  Argument tags and counts are checked at the runtime boundary.
- A TypeScript library build writes `name.zx` + `name.zx.d.ts`; sources import the image
  directly and the linker rebases its modules and functions.
- PNG/WebP resources pass through undecoded; decoders are optional host
  modules. Desktop text uses Pango/Cairo only inside the optional UI host.
- C hosts embed with `zx_initialize`, `zx_export` and `zx_call`
  ([src/zx/runtime.h](../src/zx/runtime.h)); retained values need module
  globals, runtime roots, a call frame or a `ZxRoots` scope.

### Standalone runtime

`make -j1 runner-portable` builds `build/libzx.a` without compiler sources,
provider discovery, a display, file mapping or the launch digest store. Ports
supply the context-switch interface in `src/zx/context.h`; the existing POSIX
implementation is one host, not part of the archive. The engine currently uses
C11 thread-local storage, alongside the shared C99 module interfaces.

An embedder supplies image bytes through `zx_load` (eager checked decoding) or
`zx_load_resident` (checked validation, lazy function decoding). Resident bytes
and resource payloads remain borrowed until runtime disposal. A host that owns
a mapping sets `ZxProgram.release_image`; disposal calls it once after releasing
the decode tables and resource records. The file launcher supplies this callback
and keeps its existing verified-digest policy. Its filesystem entry points are
declared separately in `src/platform/image.h`; portable runtime and memory-loader
headers do not advertise functions excluded from the archive. Trusted loading
remains an explicit host responsibility and does not replace validation of new input.

Run `python3 tests/zx-image/run.py` for the specification's minimal vector,
malformed images and fresh TypeScript/C99 bodies through a separately linked
archive consumer, the SDK inspector and the headless core launcher. The consumer
checks eager and resident execution, borrowed static/mapped buffers, explicit
ownership transfer and cleanup after rejected input. This focused gate does not
establish full instruction or platform conformance.

The same fresh TypeScript and C99 images also execute through the portable
TypeScript interpreter in Node. This checks the second implementation's current
operation names and numeric IDs; browser compilation and installed platform
providers require their own target checks.

`python3 tests/zx-image/wire_framing.py` builds a separate C99 consumer of the
existing image and operation definitions without linking the compiler, runtime
archive or a provider. It checks record framing, selected table references and
initializer ownership on the published vector, malformed variants and current
C99/TypeScript images. This is not the semantic verifier: SSA, dominance,
instruction typing, descriptor references and capabilities remain coupled to
`read01.h`. The shared `src/zx/wire.h` header contains container/type declarations,
opcode/type tables, neutral memory selectors/shape rules and header helpers using
only C99 standard headers. The independent consumer also checks memory shapes
and rejects malformed selectors/counts/results with the current reader; the same
saved memory consumer executes on core and TypeScript. Current
compiler/runtime headers consume it without a second declaration set. Remaining
semantic metadata, provider interfaces and validation still need separation.

Compiler operation directories live in the owning project's external cache.
The driver tracks directories it creates independently of frontend arenas,
removes them on completion and retires outstanding directories during process
exit after fatal diagnostics. `python3 tests/compiler/driver_scratch.py` checks
native compiler startup, compilation and linking failures, successful saved-image
execution and preservation of an existing output when a build fails.

### Unfinished separation

The exact finite binary64 accumulator has moved from runtime Math code into
`modules/math/sum.h`. A direct C99 caller and a TypeScript caller of a compiled
C99 adapter exercise the same header in saved images. The runtime's
`Math.sumPrecise` wrapper still owns iterable validation, exceptions, exceptional
values and zero-sign selection. Its removal, the browser's duplicate Math
implementation, and Math coercion/namespace extraction remain unfinished.
`python3 tests/zx-image/math_sum.py` checks this numeric core separately from
JavaScript compatibility behavior; neither result establishes runtime neutrality.

The archive builds independently of the compiler, but still contains language
compatibility behavior: JavaScript coercions, builtins and object exotics, plus
Lua operators and runtime-facing debug/coroutine adapters. Reusable algorithms
already extracted into shared module headers do not by themselves remove those
adapters. Moving each family into portable C99 module bodies requires its
language differentials, affected consumers and performance checks.

`src/zx/lua/native.json` separately selects the binary encoder and optional Lua
frontend for dynamic compilation. That compiler-bearing provider is outside the
standalone archive. Optional guest native compilation also depends on compiler
lowering. Wire operation metadata is shared today, but generation of all encoder,
verifier, inspector and backend metadata from one schema remains unfinished.
These gaps must be closed without changing ZX01 bytes merely to rename or
reorganize implementation code.

Compiler-cache jobs keep their compiler/linker temporary files in the same
managed external cache scope as their objects. Native-provider preparation also
uses a per-project cache directory. Those temporary scopes clean up after both
success and failure; `make -jN` also bounds the Python worker pool. Verify with
`python3 tests/compiler/cache_scratch.py`. Persistent archives remain cached;
benchmark evidence belongs with the benchmark, not in temporary directories.

## Services and natives

- `service("name")` binds an optional host callable with string requests and
  replies. An explicitly unbound service returns `undefined`. A provider
  descriptor with `"native": null` declares that contract for Linux, just as
  `"web": null` does for browsers. The launcher preserves the declared name
  while checking all other imports. `modules/host` owns the
  per-runtime registry. `modules/http` supplies polled UTF-8 transfers through
  libcurl, Android HTTP or browser fetch.
- `native("module.name")` binds a C function directly via
  `modules/<module>/native.json` (sources, pkg-config packages, registration).
  C objects cross as userdata with a `ZxClass` finalizer and methods object.
  In its `web` block a module can list browser `features` that its C code needs,
  such as `webgl2`, and under `engine` the natives whose values and callbacks live in
  the C engine; an image that uses one of these runs in that engine as a whole.
- Browser builds link the selected providers and the C value engine into one
  WebAssembly module; calls use scoped value handles and preserve aliasing,
  cycles and mutations.

### Window operations

The linker and the saved-image runner recognize an explicit list of window imports.
Linux resolves even cold imports before initialization. Android binds
them to the activity. For Linux and browser UI images, the capability query
`window.pictureInPictureAvailable` returns false. The host also returns
false for `window.enterPictureInPicture`, `window.backgroundPlayback` and
`window.keepScreenOn`, which Android honors by keeping the window's screen on.
It retains no listener. Calls to
`window.pictureInPicture`, `window.tilt` and `window.accessibilityEnabled`
raise an error naming the unavailable operation.
`window.textSize(text, size, weight)` gives the width and height of a line in the
window's font, or nothing while it opens. Tilt and accessibility require real
sensor or accessibility state. These bindings are unavailable to headless
Linux and browser images and to downloaded guests. Windows runs UI images
([Windows](windows.md)) but registers none of these bindings.
On an open X11 window, `native("window.control")` accepts an action string and
returns whether the host accepted the request. Check `available` before using
`clientFrame` to hide system decorations. Use `systemFrame` to restore them.
Call `move` or `resize` from a primary pointer press to start a desktop move or
bottom-right resize. `minimize` and `toggleMaximize` ask the window manager to
change state. Check `fullscreenAvailable` before offering `toggleFullscreen`.
`keepAbove` and `keepNormal` change the stacking layer. `hide` withdraws the
window while the app keeps running. `show` returns it with the same state,
raises it and asks for the focus. `started ID` completes the startup notification
of another launch that this window answered. `opacity N` sets a
percentage for compositing window managers. `size WIDTH HEIGHT` resizes the
window without moving it. `bell` rings the display's bell.
`urgent` asks the desktop to point out the window until it gets the focus. Read the
resulting state from `viewport()`. `native("window.position")` returns the client area's `{x, y}` on
the desktop, or `undefined` while the window is hidden. `monitorBounds()` then
returns the monitor with the pointer.
Embedded windows and unsupported hosts return false.

`<window>` takes the initial state of an X11 window: `minimized`, `maximized`,
`fullscreen`, `alwaysOnTop` and `utility`, which keeps it on every workspace and
out of task lists. `windowRole` sets `WM_WINDOW_ROLE`. `display` names the X11
display to open on, and programs started by the app inherit it. The window
completes the startup notification in `startupId` or `DESKTOP_STARTUP_ID`, and
removes the variable so that child programs do not repeat it.

A window that starts with `bg="transparent"` shows the desktop wherever its contents
do not cover it. Check `transparentAvailable`: it is false without a compositing
manager and in a window that started with another background. `bg` can later change to
a color and back. Run
`python3 tests/window-states/run.py` to check these under xfwm4 on a private
display.

X11 windows need a server with DRI3 to share pictures with the GPU. A nested server
such as Xephyr has none, and the driver then draws on the processor. Set
`ZIRAN_X11_GPU=device` in the environment of such a session. Its windows draw on the
first hardware GPU that EGL lists and send only changed pixels through shared memory,
at most once per display refresh. The server needs MIT-SHM and Present on the same
computer. Without a hardware GPU the app ends with an error. Leave the variable unset
on a server with DRI3. Run `python3 tests/gpu-ui/run-x11.py --device` to check a
computer's GPU on a private display.

Run `python3 tests/window-host/run.py` for the [Linux contract](../tests/window-host/run.py)
and add `--web` to check the [same image in Chromium](../tests/window-host/web.mjs).

## Shared modules

[Petal Catch](libgdx.md#play-petal-catch) links a [Java](java.md) game and a
TSX launcher to the same `gdx` exports. Java updates positions and collisions.
TSX forwards frames and pointer events. The game runs without a JVM and imports
no audio provider.

| Capability | Code linked into ZX | Platform or provider work |
| --- | --- | --- |
| Vectors and collisions | `gdx.c` adapts `Vector2` and `Rectangle`. It includes `math/ziran_vector.h`, also used by `math/ziran_physics.h`. | These two types run headlessly. The existing physics solver is part of the math provider. |
| Sprites and input | `gdx/game.c` manages lifecycle, pointer state, viewport and draw order. It uses affine transforms from `math/ziran_batch.h` and builds image elements. | The UI host supplies events, decodes image resources and draws the elements. |
| Audio | The optional `gdx/audio.c` entry tracks sound instances and music controls. | The existing audio provider plays the resource and controls voices on the target. |
| LÖVE | The Lua support compiles game code into ZX and links the LÖVE API. | The LÖVE provider uses shared batch and physics headers. It still contains framework logic alongside window, input and drawing operations. |
| Three.js | The TypeScript interface links portable objects from `three/objects.c`. | The Three.js provider supplies native components and model handling. The UI host renders scenes. |

A C file imported as portable source goes through the C99 language support. A file
listed as provider code in `native.json` is built for the host. A header can be
shared between both, as the math examples show. See the [module model](vision.md)
for the migration of reusable code into ZX.

## UI boundary

- Components return UI values; TSX attribute and child expressions become
  reactive bindings read when the host refreshes. Ordinary TypeScript keeps
  value semantics.
- Native, Android and the browser host the same scene. Android uses system
  EditText for IME, selection and clipboard. The browser draws the scene with
  WebGL 2 and mirrors the accessibility tree into transparent DOM elements,
  whose text fields serve IME, selection and clipboard.
  Headless modules import neither adapter.
- CSS parsing, cascade and property values live in `src/ui/css` and
  `src/zx/styles`; `modules/mui` adds theme tokens. Stylesheets are resources
  delivered to the optional UI host — none of this belongs to headless ZX
  execution.

## Module packages

Reusable logic lives in pinned module repositories
([boundaries](../modules/repositories.md)). Packages publish to the registry
and install with `ziran install`; the verified terminal pins and staged
digests are diagrammed in [package-flow.svg](package-flow.svg).

## Migration and security

- The checked TypeScript language supports the documented subset
  ([typescript.md](typescript.md)) and rejects unsupported constructs with a
  source location.
- Reviewed security modules carry per-module findings and source fingerprints:
  [security-audits.md](security-audits.md).
