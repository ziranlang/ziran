# Remaining ZX architecture and libGDX work

See [architecture](../docs/architecture.md) for the shared ZX program, standalone
LLVM native build routes. The [libGDX reference suite](../tests/coverage/README.md#libgdx)
tracks individual signatures.

Use the [ZX specification](zx/image.md) for proposed image,
optimizer and execution changes. Its [acceptance criteria](zx01/acceptance.md)
separate portable module coverage, compiled execution and application speed.

The [ZX implementation and measurements](zx01/README.md) covers shared
optimization before serialization, downloaded apps, backend selection and the
evidence required to change the format or retire existing code.

## Shared capabilities

Use [portable C modules](../docs/vision.md) with typed ZX exports. Keep one
implementation of each reusable operation. Extract existing code at its first
shared use and migrate its existing caller in the same change. Keep the public
framework APIs stable throughout.

Each module publishes its C entry through `zx_module_init` and `zxv_export`.
Generate editor declarations from that entry. Keep dependencies in the package
manifest and lockfile. Describe host bindings in `native.json` for the supported
targets. A missing capability must produce a clear error naming the requirement.

| Area                | Shared implementation                                                                                                    | Framework responsibility                                                          |
| ------------------- | ------------------------------------------------------------------------------------------------------------------------ | --------------------------------------------------------------------------------- |
| Math and simulation | Extend `modules/math` geometry, transforms and physics primitives                                                        | Precision, units, object mutation and return values                               |
| Drawing             | Reuse `ziran_batch.h` for sprite data and transforms. Extract common texture and draw operations from existing renderers | `SpriteBatch` state, draw order, projection, flush and disposal rules             |
| Files and media     | Use assets, storage and audio modules. Share decoding, mixing and resource ownership where semantics agree               | File roots, streaming and sound controls, asset reference counts                  |
| Windows and input   | Host operations deliver frames, resize, focus, keys and pointer events                                                   | Lifecycle order, coordinate conversion, input dispatch and cancellation           |
| UI and 3D           | Share layout, text, mesh and rendering operations that agree across consumers                                            | Scene2D actors, actions and event propagation, libGDX model and material behavior |

- [ ] Move reusable computation from the [current providers](../docs/architecture.md#shared-modules)
      into portable modules. Keep OS, GPU, audio device
      and browser operations in explicit providers. Use module dependencies and
      provider descriptions to remove framework-specific branches from build tools.
- [ ] Keep LÖVE, Three.js and libGDX as independent consumers. Verify existing
      framework coverage before and after each extraction. Compare pixels, event
      order, allocations and frame times on representative scenes. Keep math and
      other headless use cases independent of a window or audio device.

## libGDX compatibility

- [ ] Measure frame output and input behavior against a libGDX renderer.
      Extend the [Petal Catch](../docs/libgdx.md#play-petal-catch) host coverage with
      automatic focus events, multitouch, keys and audio across platforms.
- [ ] Expand by real client needs through fonts, atlases,
      asset management, tile maps, Scene2D, shaders and 3D. Scope Box2D and Bullet
      independently. Existing physics primitives alone cannot establish their parity.

## Compile Java source directly to ZX

- [ ] Extend the [Java subset](../docs/java.md) with overload resolution
      and checked access rules.
- [ ] Establish Java behavior for integer overflow, float rounding, arrays,
      identity, nulls, initialization order and exceptions. Use portable library
      modules for the required `java.lang` and `java.util` subset. Keep framework
      package names and overload bindings in module declarations. Extend ZX only for
      semantics that cannot be expressed correctly with existing operations, and
      update each affected execution path together.

## Remaining cross-target verification

- [ ] Check the profile, resource, error and export behavior of reopened images
      on each host. Compare native build time and binary size under the same settings.
