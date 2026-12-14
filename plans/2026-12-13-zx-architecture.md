# Remaining ZX architecture and libGDX work

See [architecture](../docs/architecture.md) for the shared ZX program, standalone
`zx2c` and native build routes. The [libGDX reference suite](../tests/coverage/README.md#libgdx)
tracks individual signatures.

## Shared capabilities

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

## libGDX compatibility

- [ ] Extend `modules/gdx` beyond `Vector2` and `Rectangle`.
  Cover `ApplicationListener`, `Gdx` services, `Vector2`, `Rectangle`, a viewport,
  `Texture`, `SpriteBatch`, basic sound and music. Use the upstream
  [simple game](https://libgdx.com/wiki/start/a-simple-game) as the scope guide.
- [ ] Run one small game on desktop, browser and Android. Check movement and
  collisions against a fixed input sequence, rendered frames, touch after resize,
  pause and resume, audio and resource disposal. Track unsupported calls explicitly.
- [ ] Expand by real client needs through `Game` and `Screen`, fonts, atlases,
  asset management, tile maps, Scene2D, shaders and 3D. Scope Box2D and Bullet
  independently. Existing physics primitives alone cannot establish their parity.

## Compile Java source directly to ZX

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

## Remaining cross-target verification

- [ ] Check the profile, resource, error and export behavior of reopened images
  on each host. Compare native build time and binary size under the same settings.
- [ ] Keep the public guides and diagram synchronized with the supported source
  and framework subsets.
