# Ziran architecture

Every source frontend produces a linked ZX program. The compiler can keep
that program in memory or save it as a portable [ZX03 image](../plans/zx03/image.md).
The same program can run on a ZX host or become a native executable.

C has three roles here. Ziran itself is written in C. The C99 frontend accepts
C source alongside the other languages. The native backend also **writes C**
from linked ZX instructions, regardless of the original language.

| Command | What happens to the application |
| --- | --- |
| `ziran build main.ts` | Saves the portable program as a `.zx` image. |
| `ziran run main.zx` | Loads the image and runs its instructions on the ZX interpreter. |
| `ziran build main.zx --target web` | Packages the image, browser runner and selected providers. |
| `zx2c main.zx` | Writes a C translation unit to standard output. |
| `ziran build main.zx --target native` | Emits C, compiles it and links the ZX runtime and selected host code. |

<img src="ziran-architecture.svg" width="840" alt="Language frontends link a ZX program for direct execution or translation to native code through zx2c">

Language, framework and target are independent choices. The experimental
[Java frontend](java.md) can compile a game that imports [libGDX](libgdx.md).
TypeScript, JavaScript, C and Lua can import the same `gdx` module. Its C code
and shared math operations join the application in ZX. The game logic runs on ZX without a JVM
or a framework-specific execution engine. The upstream comparison runs on a JDK.
Android packaging also uses Java tools to build the platform activity.

## Source ownership

| Path | Owns |
| --- | --- |
| `src/compiler/` | driver, TS/TSX, JavaScript, C99, Lua and Java frontends, structural type checker, module linker, instruction lowering, ZX encoder, native build driver, arena allocation in `memory.c`, UTF-16 interning in `modules.c` |
| `src/zx2c/` | Image-only command, shared emission and feature analysis, generated host startup |
| `src/zx/` | image encode/decode, tagged values, loading, execution, exports, closures, collection — no UI, X11, SQLite, Node or JavaScript dependency |
| `src/zx/ui/` | optional native adapter: host lifetime, node properties, reactive tree, text editing, control actions, pointer input |
| `src/ui/` | layout flow/flex/text, UTF-8 editing, CSS parsing and cascade, shared select/popup state, accessibility |
| `src/platform/` | X11/Android rendering and the browser execution/DOM host |
| `tools/web/` | optional browser host packaging; app sources are already ZX |
| `modules/` | pinned generic SDK modules with their own Git history |
| `apps/<owner>/` | products: `apps/waozi/`, generic `apps/kryon/`, Harmony builds in `apps/harmony/` |
| `examples/<name>/` | self-contained development examples |
| `build/` | final tools, images, packages and executables |

## ZX images

- `ZX03` stores typed blocks, named exports, explicit imports and resources.
  The loader verifies each image before execution. Use `--target zx02` for
  readers that require the [legacy register format](zx02.md).
- Numbers are IEEE-754 doubles; strings keep TypeScript's UTF-16 indexing.
  Argument tags and counts are checked at the runtime boundary.
- A TypeScript library build writes `name.zx` + `name.zx.d.ts`; sources import the image
  directly and the linker rebases its modules and functions.
- PNG/WebP resources pass through undecoded; decoders are optional host
  modules. Desktop text uses Pango/Cairo only inside the optional UI host.
- C hosts embed with `zx_initialize`, `zx_export` and `zx_call`
  ([src/zx/runtime.h](../src/zx/runtime.h)); retained values need module
  globals, runtime roots, a call frame or a `ZxRoots` scope.

## Services and natives

- `service("name")` binds an optional host callable with string requests and
  replies; a missing provider returns undefined. `modules/host` owns the
  per-runtime registry. `modules/http` supplies polled UTF-8 transfers through
  libcurl, Android HTTP or browser fetch.
- `native("module.name")` binds a C function directly via
  `modules/<module>/native.json` (sources, pkg-config packages, registration).
  C objects cross as userdata with a `ZxClass` finalizer and methods object.
- Browser builds link the selected providers and the C value engine into one
  WebAssembly module; calls use scoped value handles and preserve aliasing,
  cycles and mutations.

## Native compilation

Use `ziran build --target native` to produce an executable. Use `zx2c` when
another build system needs C or when you want to inspect the generated code.

```sh
make zx2c
./ziran build examples/greetings/main.ts -o build/greetings.zx
build/zx2c build/greetings.zx -o /tmp/greetings.c
build/zx2c - < build/greetings.zx > /tmp/from-stdin.c
./ziran build build/greetings.zx --target native -o build/greetings
```

`zx2c` needs only the translator and the full image. It validates the image,
generates functions and embeds their matching ZX metadata and resources.
Compiling the result requires the matching SDK headers, ZX runtime, host and
any providers the application uses. The Ziran driver handles that selection,
including library paths and package locks. Windows uses the same emitter with
its target compiler. No source parser runs inside `zx2c`.

For a host with its own entry point, generate functions and metadata together.

```sh
build/zx2c build/greetings.zx --functions-only -o /tmp/functions.c --metadata-out /tmp/native.zx
```

Load the matching metadata and call `zx_native_bind` before initialization.
Keep the full portable image. The smaller native metadata can replace compiled
function bodies with stubs and depends on those exact C functions. Android app
builds use this mode through `ziran emit-native` and the NDK. The Android
**document runner** opens complete portable images directly.

By default, the emitter compiles every linked function. An explicit
`ZIRAN_NATIVE_PROFILE` can select a subset by call count. It must match the
image hash. The remaining functions retain their ZX instructions. The ZX
interpreter also serves dynamically loaded code, including a portable child app
opened by a native parent. Compiling Lua to ZX requires no separate Lua VM.

## Shared modules

The linker combines application and library code through typed exports.
Reusable operations belong in portable C modules that compile to ZX. Framework
bindings own their public behavior, such as argument conventions and mutation.

The distinction is easiest to see in [Petal Catch](libgdx.md#play-petal-catch).
The Java class updates positions and collisions. Its TSX launcher forwards
frames and pointer events. Both link to the same `gdx` exports. The launcher
imports only the capabilities it uses, so the game needs no audio provider.

| Capability | Code linked into ZX | Platform or provider work |
| --- | --- | --- |
| Vectors and collisions | `gdx.c` adapts `Vector2` and `Rectangle`. It includes `math/ziran_vector.h`, also used by `math/ziran_physics.h`. | These two types run headlessly. The existing physics solver is part of the math provider. |
| Sprites and input | `gdx/game.c` manages lifecycle, pointer state, viewport and draw order. It uses affine transforms from `math/ziran_batch.h` and builds image elements. | The UI host supplies events, decodes image resources and draws the elements. |
| Audio | The optional `gdx/audio.c` entry tracks sound instances and music controls. | The existing audio provider plays the resource and controls voices on the target. |
| LÖVE | The Lua frontend compiles game code into ZX and links the LÖVE API. | The LÖVE provider uses shared batch and physics headers. It still contains framework logic alongside window, input and drawing operations. |
| Three.js | The TypeScript interface links portable objects from `three/objects.c`. | The Three.js provider supplies native components and model handling. The UI host renders scenes. |

A C file imported as portable source goes through the C99 frontend. A file
listed as provider code in `native.json` is built for the host. A header can be
shared between both, as the math examples show. See the [module model](vision.md)
for the migration of reusable code into ZX.

## UI boundary

- Components return UI values; TSX attribute and child expressions become
  reactive bindings read when the host refreshes. Ordinary TypeScript keeps
  value semantics.
- Native and Android host the same scene; Android uses system EditText for
  IME, selection and clipboard. The browser adapter creates DOM elements.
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

- The checked frontend supports the documented subset
  ([typescript.md](typescript.md)) and rejects unsupported constructs with a
  source location.
- Reviewed security modules carry per-module findings and source fingerprints:
  [security-audits.md](security-audits.md).
