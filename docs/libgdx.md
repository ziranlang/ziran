# libGDX compatibility

The [gdx module](https://git.waozi.xyz/ziran/gdx) provides a subset of the
libGDX API. It compiles to ZX as part of your program. It uses the same
[portable vector operations](https://git.waozi.xyz/ziran/math/src/branch/master/ziran_vector.h)
as Ziran physics. The binding handles names, overloads, mutating methods,
return values and float conversion. Vectors and rectangles work headlessly.

## Prepare the SDK

Run these examples from the Ziran checkout. If the module directories are
empty, initialize the pinned submodules used by the game and math examples.

```sh
git submodule update --init modules/gdx modules/math modules/ui
```

The optional audio entry uses `modules/audio` and its provider dependencies.
The upstream reference suite also needs a JDK. Playing the example uses the
ordinary Ziran toolchain.

## Play Petal Catch

The [TSX launcher](../examples/gdx/main.tsx) imports [Catch.java](../examples/gdx/Catch.java)
for the simulation, a PNG for the flower and `gdx` for input and drawing. Tap or
drag to catch flowers. Missing three ends the round. The game advances at 45
simulation ticks per second and uses a 320 × 480 world.

```sh
./ziran run examples/gdx/main.tsx
./ziran build examples/gdx/main.tsx -o build/petal-catch.zx
./ziran build build/petal-catch.zx --target native -o build/petal-catch
./ziran build build/petal-catch.zx --target web -o build/petal-catch-web
```

Serve the browser output over HTTP and open `petal-catch-web.html`. Keep the
JavaScript and ZX files beside it. For Android, with the SDK and NDK set up,
run the following from the same checkout.

```sh
ZIRAN_ANDROID_PACKAGE=org.ziranlang.example.petalcatch \
ZIRAN_ANDROID_APK="$PWD/build/petal-catch.apk" \
./android/build.sh build examples/gdx/main.tsx
```

All three targets use [the same ZX program model](architecture.md). The Java
language support compiles the game logic directly into ZX. Android's platform activity
hosts the app. No target loads a libGDX JAR or needs a JVM for the game logic.

## What the compatibility layer provides

The module has twelve independently importable C entries. The SDK supplies the
host window, input events, image resources and audio provider. Your launcher
connects them to the framework API.

| Entry | Supported behavior | Current limits |
| --- | --- | --- |
| [`gdx.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/gdx.d.ts) | Mutable `Vector2` and `Rectangle` objects and selected overloads | See the declarations for the exact operations. |
| [`vector3.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/vector3.d.ts) | Mutable 3D vectors, cross products, distances, interpolation and tolerance predicates | Matrix and quaternion operations remain untested. |
| [`arrays.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/arrays.d.ts) | `IntArray`, `FloatArray`, `ByteArray`, `ShortArray`, `BooleanArray` and UTF-16 `CharArray` | Random operations, long arrays and numeric-to-text append overloads remain unsupported. |
| [`geometry.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/geometry.d.ts) | `Circle`, `Ellipse`, `GridPoint2` and `GridPoint3` | See declarations for supported overloads. |
| [`math.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/math.d.ts) | Deterministic `MathUtils` arithmetic, angle and rounding operations | Random operations and exact 64-bit overloads remain unsupported. |
| [`gl.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/gl.d.ts) | Numeric GL20/30/31/32 tokens, including inherited values | No OpenGL entry points are implemented by this entry. |
| [`collections.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/collections.d.ts) | Six object/primitive maps, stateful iterators and generic arrays | Class-token constructors, table capacity internals and random operations remain unsupported. |
| [`color.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/color.d.ts) | Mutable RGBA colors, arithmetic, interpolation, hex and packed pixel conversion | HSV conversion remains unsupported. |
| [`contracts.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/contracts.d.ts) | Tokens, enums, key names, alignment and version comparisons | Value contracts do not implement the enclosing renderer or service. |
| [`records.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/records.d.ts) | Headless model/style fields and copies, glyph fields, socket hints and vertex metadata | No Scene2D widget drawing, font loading, model rendering or socket connections. |
| [`game.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/game.d.ts) | `ApplicationListener` callbacks, `Game` and `Screen`, `Gdx.graphics`, `Gdx.input`, `FitViewport`, `Texture` and `SpriteBatch` | One active listener, one pointer, a centered viewport and axis-aligned images. |
| [`audio.c`](https://git.waozi.xyz/ziran/gdx/src/branch/master/audio.d.ts) | `audio.newSound(resource)` and `audio.newMusic(resource)` use the shared audio provider. Sound supports multiple voice IDs. | Imported resources only. Set music looping before playback. Browsers require user activation. |

`createApplication(listener)` returns the launcher controls. Pass a clock in
milliseconds and the current width and height to `frame`. The first valid
frame calls `create`, `resize` and `render` in order. Later frames call
`resize` when dimensions change. `getDeltaTime()` returns seconds. The first
frame after `resume()` starts at zero. Forward pointer events to `pointer(x,
y, down)` and send `pause()`, `resume()` and `dispose()` as appropriate for
the host. A `Game` hides the old screen on replacement. Its owner decides
when to dispose the screen and any shared resources.

`FitViewport.update` fits the world inside the window. `project` returns
bottom-left coordinates. `unproject` takes top-left pointer coordinates. To
draw, pass an imported image and its dimensions to `new Texture(image, w, h)`
and give `new SpriteBatch(viewport)` the fitted viewport. Enclose `draw` calls
in `begin()` and `end()`. Place `batch.view()` in the TSX tree. The batch uses
[shared affine transforms](https://git.waozi.xyz/ziran/math/src/branch/master/ziran_batch.h)
and emits ordered ZX image elements. These constructors and launcher methods
are Ziran adaptations. Desktop libGDX launchers, arbitrary Java dependencies,
OpenGL calls, Scene2D widget rendering and 3D applications require additional work.

## Use the math bindings

From a TypeScript file under `examples/gdx/`, import the SDK source directly.

```ts
import { print } from "ziran";
import { Rectangle, Vector2 } from "../../modules/gdx/gdx.c";

export function main() {
  const position = new Vector2(3, 4);
  const bounds = new Rectangle(0, 0, 3, 4);
  print(position.len());
  print(bounds.contains(position));
}
```

This prints `5` and `true`. `cpy()` creates an independent vector. Operations
such as `add`, `scl` and `nor` update their receiver and return it. Rectangles
include boundary points and require strict overlap for `overlaps`.

Vectors also support length limiting and clamping, angle queries and setters,
pivot rotation, tolerance comparisons and direction predicates. Rectangles can
merge points or rectangles, fit inside or outside a rectangle while preserving
aspect ratio, and write position or size into a supplied vector. These operations
mutate their receiver except for queries and output-vector getters.

[Java source](java.md) imports `com.badlogic.gdx.math.Vector2` and
`com.badlogic.gdx.math.Rectangle`. Lua uses `require("../../modules/gdx/gdx.c")`
and calls `gdx.Vector2(3, 4)` and `v.len()` with dot syntax. C uses
`zxv_import("../../modules/gdx/gdx.c", "Vector2")` and `zxv_call2`.
Each language calls the same typed C exports. See the
[generated declarations](https://git.waozi.xyz/ziran/gdx/src/branch/master/gdx.d.ts)
for the method list.

## Measure compatibility

```sh
npm run coverage:libgdx
npm run coverage:libgdx -- --output /tmp/libgdx.json
```

The reference runner needs a JDK, Node, Chromium and LuaJIT 2.1. Set
`ZIRAN_LUAJIT_REFERENCE` or pass `--lua-reference /path/to/luajit` when the
executable is outside `PATH`. LuaJIT checks ordinary Lua byte strings and nil
arguments independently; it is a test dependency and adds no API signatures.

The [coverage report](https://ziran-lang.org/coverage/libgdx) lists every measured
signature and its Java and TypeScript results. The
[reference runner](../tests/coverage/README.md#libgdx) verifies the pinned
[libGDX 1.14.2](https://github.com/libgdx/libgdx/releases/tag/1.14.2) core JAR and
inventories declared public types, nested types, fields, constructors and
method overloads by package. Each measured case compares the upstream Java
result with both a Java and a TypeScript client compiled to ZX. The runner also
executes each language's image on the portable runtime, as a native executable
and in headless Chromium, comparing each result with the same upstream value.
`--zx-only` skips those targets for a focused development check and cannot emit
published suite results. A method with
passing probes can still have untested inputs. A row without a comparison
stays untested. The reference JDK and JAR stay outside distributed applications.

The verified checkpoint passes **3,030 of 14,986** inventoried signatures
(20.22%): 158 constructors, 1,948 fields and 924 methods. The fixed 20% target
is 2,998 signatures. All 5,521 expressions per language match the pinned Java
reference through Java and TypeScript on ZX, native, portable and Chromium.
The remaining 11,956 signatures retain their untested status. Numeric GL tokens
and enum constants measure values and identity, rather than graphics calls.
All 30 examples for the five affected entries also pass across the six source
languages. The denominator and existing case IDs remain unchanged.

The suite also replays 540 ticks of Petal Catch against upstream. It compares
positions, velocity, catches and misses at 54 checkpoints from both ZX clients.
The replay has its own result and adds no signatures to the API score.

The inventory excludes platform backends and extensions. Rendering, input,
audio, Java language conformance, Box2D and Bullet need separate checks.
