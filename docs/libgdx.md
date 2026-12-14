# libGDX compatibility

The [gdx module](https://git.waozi.xyz/kryon/gdx) provides a subset of the
libGDX API. It compiles to ZX as part of your program. It uses the same
[portable vector operations](https://git.waozi.xyz/ziran/math/src/branch/master/ziran_vector.h)
as Ziran physics. The binding handles names, overloads, mutating methods,
return values and float conversion. Vectors and rectangles work headlessly.

## Use the bindings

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

[Java source](java.md) imports `com.badlogic.gdx.math.Vector2` and
`com.badlogic.gdx.math.Rectangle`. Lua uses `require("../../modules/gdx/gdx.c")`
and calls `gdx.Vector2(3, 4)` and `v.len()` with dot syntax. C uses
`zxv_import("../../modules/gdx/gdx.c", "Vector2")` and `zxv_call2`.
Each language calls the same typed C exports. See the
[generated declarations](https://git.waozi.xyz/kryon/gdx/src/branch/master/gdx.d.ts)
for the method list.

## Measure compatibility

```sh
npm run coverage:libgdx
npm run coverage:libgdx -- --output /tmp/libgdx.json
```

The [reference runner](../tests/coverage/README.md#libgdx) verifies the pinned
[libGDX 1.14.2](https://github.com/libgdx/libgdx/releases/tag/1.14.2) core JAR and
inventories declared public types, nested types, fields, constructors and
method overloads by package. Each measured case compares the upstream Java
result with both a Java and a TypeScript client compiled to ZX. A method with
passing probes can still have untested inputs. A row without a comparison
stays untested. The reference JDK and JAR stay outside distributed applications.

The inventory excludes platform backends and extensions. Rendering, input,
audio, Java language conformance, Box2D and Bullet need separate checks.
