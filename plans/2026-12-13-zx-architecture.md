# One ZX program across languages and targets

Proposed architecture and migration order. The first deliverable is a standalone
`zx2c` built from the existing emitter. The first application milestone is a
playable libGDX example using the same shared modules as other Ziran programs.
Java source support can progress independently of both.

## The boundary

Every frontend produces the same linked `ZxProgram`. Its portable representation
is a complete [ZX image](../docs/bundle.md). A build can pass the program in
memory without writing an intermediate file. Saving and reopening the image
must preserve program behavior. Keep the existing ZX02 wire format for this
refactor.

```text
TypeScript / TSX / JavaScript    Lua    C99    Java (proposed)
                 language frontends and one linker
                               |
                linked ZxProgram  <-->  portable .zx
                       |                     |
                ZX execution            zx2c emitter
                on a host                    |
                                       generated C
                                             |
                                   target compiler + linker
                                             |
                                      native application
```

Both paths use ZX values, modules, calls and host interfaces. Language choice,
framework choice and execution target are independent. A game imports `gdx`
just as an application imports a library. Framework code enters the program
through the linker. Adding a frontend requires no new execution engine.

## 1. Separate ZX tools from source compilation

- [ ] Make the existing loader, encoder and program definitions available to
  tools without linking the source parsers. Start with `src/zx/load.c`,
  `src/compiler/image.c` and `src/compiler/compiler.h`. Keep one opcode definition
  in `src/zx/instructions.def` for the interpreter and C emitter. Preserve module
  identities, export signatures, function IDs, resource bytes and entry points.
- [ ] Split the reusable C emitter out of `src/compiler/native.c`. Give it a
  linked program, emission options and output streams. Move UI feature detection
  and provider selection into shared build analysis. Keep platform startup code,
  library paths, SDK locks and compiler invocation in the host build tools.
  A console program must still link and run without graphics dependencies.
- [ ] Build `build/zx2c` as a small CLI over that same emitter. Its inputs are
  ZX images or standard input. It should run without the original project,
  language parsers, a display or the target C compiler. The generated code still
  needs the matching ZX headers, runtime and selected providers at link time.

The first proposed command emits a complete translation unit. The second emits
functions and matching metadata for an embedding host such as Android.

```sh
build/zx2c game.zx -o game.c
build/zx2c game.zx --functions-only -o functions.c --metadata-out native.zx
```

- [ ] Route `ziran emit-native`, `build --target native`, Windows and Android
  application builds through the same implementation. Keep existing CLI behavior
  for coverage tools and SDK consumers. The Android document runner continues to
  load portable images. Keep web packaging and `ziran run` independent of `zx2c`.
- [ ] Keep native metadata paired with its generated functions. It can contain
  stubs and must stay separate from the complete portable image. Preserve Lua
  instructions required for function dumps, profile hashes, function counters
  and the existing choice of compiled functions. Native applications can also
  execute loaded ZX modules. Report errors for invalid input and mismatched
  profiles without silently changing execution modes.

**Exit criterion.** Translate a saved image with the source tree unavailable,
link against the SDK, and compare output, exported calls, errors and resources
with the ZX runner. Check both output modes and installed child applications.
Compare generated operations separately from diagnostic comments. The current
TypeScript source path can supply line numbers that ZX02 omits. Keep those
locations when available and omit unknown line numbers from comments.

## 2. Share capabilities across frameworks

Use [portable C modules](../docs/vision.md) with typed ZX exports. Keep one
implementation of each reusable operation. Extract existing code at its first
shared use and migrate its existing caller in the same change. Keep the public
framework APIs stable throughout.

Each module publishes its C entry through `zx_module_init` and `zxv_export`.
Generate editor declarations from that entry. Keep dependencies in the package
manifest and lockfile. Describe host bindings in `native.json` for the supported
targets. A missing capability must produce a clear error naming the requirement.

| Area | Shared implementation | Framework responsibility |
| --- | --- | --- |
| Math and simulation | Extend `modules/math` geometry, transforms and physics primitives | Precision, units, object mutation and return values |
| Drawing | Reuse `ziran_batch.h` for sprite data and transforms. Extract common texture and draw operations from existing renderers | `SpriteBatch` state, draw order, projection, flush and disposal rules |
| Files and media | Use assets, storage and audio modules. Share decoding, mixing and resource ownership where semantics agree | File roots, streaming and sound controls, asset reference counts |
| Windows and input | Host operations deliver frames, resize, focus, keys and pointer events | Lifecycle order, coordinate conversion, input dispatch and cancellation |
| UI and 3D | Share layout, text, mesh and rendering operations that agree across consumers | Scene2D actors, actions and event propagation, libGDX model and material behavior |

- [ ] Inventory what already compiles into ZX and what still lives in a provider.
  Move reusable computation into portable modules. Keep OS, GPU, audio device
  and browser operations in explicit providers. Use module dependencies and
  provider descriptions to remove framework-specific branches from build tools.
- [ ] Keep LÖVE, Three.js and libGDX as independent consumers. Verify existing
  framework coverage before and after each extraction. Compare pixels, event
  order, allocations and frame times on representative scenes. Keep math and
  other headless use cases independent of a window or audio device.

## 3. Establish libGDX compatibility

- [ ] Pin [libGDX 1.14.2](https://github.com/libgdx/libgdx/releases/tag/1.14.2)
  for reference measurements. Inventory public types, nested types, fields,
  constructors and method signatures by package. Count overloads separately
  and inherited declarations once. Report extensions separately from core.
- [ ] Add `coverage:libgdx` alongside the [existing suites](../tests/coverage/README.md).
  Compare observable results to upstream in a separate reference process.
  Distinguish untested, failing and passing behavior. Measure rendering and
  platform support separately from API presence. Keep Java language coverage
  independent. Reference tooling stays outside distributed programs.
- [ ] Implement `modules/gdx` in portable C with typed exports. Start with a
  TypeScript client and verify the same module from JavaScript, Lua and C.
  Cover `ApplicationListener`, `Gdx` services, `Vector2`, `Rectangle`, a viewport,
  `Texture`, `SpriteBatch`, basic sound and music. Use the upstream
  [simple game](https://libgdx.com/wiki/start/a-simple-game) as the scope guide.
- [ ] Run one small game on desktop, browser and Android. Check movement and
  collisions against a fixed input sequence, rendered frames, touch after resize,
  pause and resume, audio and resource disposal. Track unsupported calls explicitly.
- [ ] Expand by real client needs through `Game` and `Screen`, fonts, atlases,
  asset management, tile maps, Scene2D, shaders and 3D. Scope Box2D and Bullet
  independently. Existing physics primitives alone cannot establish their parity.

## 4. Compile Java source directly to ZX

- [ ] Add a C frontend for `.java` under `src/compiler/`. Start with packages,
  imports, classes, fields, constructors, interfaces, method resolution and
  virtual dispatch. Lower to the same ZX instructions and linker as other inputs.
  Diagnose unsupported features at the source location. JVM bytecode, JAR loading
  and a bundled JVM are outside this proposal.
- [ ] Establish Java behavior for integer overflow, float rounding, arrays,
  identity, nulls, initialization order and exceptions. Use portable library
  modules for the required `java.lang` and `java.util` subset. Keep framework
  package names and overload bindings in module declarations. Extend ZX only for
  semantics that cannot be expressed correctly with existing operations, and
  update each affected execution path together.
- [ ] Compile the same game's Java core against `com.badlogic.gdx` bindings.
  Use Ziran's host launchers. Compare the game with the earlier client on the
  same inputs and assets. Publish the supported source subset and remaining
  differences separately from framework coverage.

## Delivery and verification

Start with the tool split and the libGDX inventory. The first game drives the
shared module extractions. Java can start with headless programs and joins the
game once its source features and the `gdx` exports are ready.

For the tool split, use `examples/greetings`, `examples/lua-total`, a C99
module and a TSX view. Compare source builds with reopened images, full native
builds with profiled builds, and packaged assets with the original bytes. Run
the existing compiler, registry and [behavior](../tests/coverage/behavior/README.md)
checks relevant to the changed paths. Check native build time and binary size
against the same inputs before the split. Repeat host-specific checks on each
target before claiming support there.

Update [architecture](../docs/architecture.md), CLI help, the architecture
diagram and generated site documentation as each boundary lands. Clarify where
the ZX interpreter runs, including in native applications, and distinguish it
from a language-specific interpreter. Keep proposed tools out of current usage
instructions until they ship.
