# Ziran architecture

The compiler and runtime are C. The compiler checks sources and emits typed ZX
images; the runtime executes an image without a UI, and the same image can be
lowered to a native executable. No Node process runs during ZX or native
compilation.

<img src="ziran-architecture.svg" width="720" alt="Sources in TypeScript, Lua and C99 compile through the ziran compiler into a ZX02 image executed by native, core, portable, web and Android runners">

## Source ownership

| Path | Owns |
| --- | --- |
| `src/compiler/` | driver, lexer, TS/TSX parser, structural type checker, module linker, instruction lowering, ZX encoder, native emitter; arena allocation in `memory.c`, UTF-16 interning in `modules.c` |
| `src/zx/` | image encode/decode, tagged values, loading, execution, exports, closures, collection — no UI, X11, SQLite, Node or JavaScript dependency |
| `src/zx/ui/` | optional native adapter: host lifetime, node properties, reactive tree, text editing, control actions, pointer input |
| `src/ui/` | layout flow/flex/text, UTF-8 editing, CSS parsing and cascade, shared select/popup state, accessibility |
| `src/platform/` | X11/Android rendering and the browser execution/DOM host |
| `tools/web/` | optional browser host packaging; app sources are already ZX |
| `modules/` | pinned generic SDK modules with their own Git history |
| `apps/<owner>/` | products: `apps/waozi/`, generic `apps/kryon/`, Harmony builds in `apps/harmony/` |
| `examples/<name>/` | self-contained development examples |
| `build/` | ignored generated headers, C, JavaScript, images and executables |

## ZX images

- `ZX02` is one container for libraries, programs and UI entry points: a
  dependency-ordered module table, named typed exports, UTF-16 strings,
  functions, instructions and a separate MIME-typed resource table.
- Numbers are IEEE-754 doubles; strings keep TypeScript's UTF-16 indexing.
  Argument tags and counts are checked at the runtime boundary.
- A library build writes `name.zx` + `name.zx.d.ts`; sources import the image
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

ZX instructions lower to C operations, calls and branches; the system C
compiler (or the Android NDK) produces the executable. Native executables
contain no instruction interpreter, no Node dependency and no runtime
TypeScript parsing. The emitter specializes known operands before emitting and
rejects invalid register/string references at build time; resources embed as
fixed-width octal C string literals.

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
