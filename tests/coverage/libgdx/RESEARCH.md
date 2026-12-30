# libGDX adapter research

The compatibility denominator is the declared public surface of libGDX core
1.14.2: 14,986 stable IDs, read by `Inventory.java` from the Maven core JAR.
The pinned JAR SHA-256 is
`a835710bb135c2c687723b9474d5620f8158af90a96e07ce492f6169d7eee8cc`.
`run.py` checks the count and SHA-256 of the sorted IDs joined with line feeds.
The digest matches both the pinned JAR inventory and the 14,986 published IDs.
Untested declarations remain in the denominator. Only executable comparisons
can change their status.

A type or nested type needs a separate runtime identity probe. `type_cases.py`
holds the general checks. `texture_cases.type_checks()` also exercises GL objects
that require a bound driver, with typed aliases and rejection of foreign values.
A constructor, field, method, class literal or entry in `java.bindings` gives no
credit to its enclosing class. The runner checks the exact owner and expression
before execution and uses the same comparison rules and targets as other cases.
The enum probes widen a typed value to an object, reject an unrelated enum,
modify the returned constants array and check fresh identity and ordering.
The map probes widen values to their base class, reject foreign types and check
mutations through both aliases. Java uses `instanceof` and TypeScript calls
`ClassReflection.isInstance`. Model, glyph, socket and UI style probes also
recover each typed record from an object reference, mutate an alias and
check the resulting state. Styles use live drawables and exercise inheritance
across button and slider hierarchies. Reflection operations have their own comparisons
against libGDX 1.14.2 `utils/reflect/ClassReflection.java`.

The collection checks follow the 1.14.2 `utils` and `maps` class hierarchies,
including `TiledMapTileLayer.Cell`. They reuse the adapter's C99 class registry
and the existing collection and map constructors. Each check widens an object,
rejects a foreign instance and observes a change made through a typed alias.
The JVM supplies the expected constructor availability, nested class flags,
assignability and membership in both directions for each parent and child.

The 3D decal adapter follows libGDX 1.14.2 `graphics/g3d/decals/Decal.java`
and `DecalMaterial.java` (Apache-2.0). It reuses the shared quaternion product,
vector, texture region and color operations. Multiplying by the conjugate
last preserves the reference rounding order even for non-unit rotations.
The tests observe cached geometry, packed colors, material sharing and
UVs on untextured regions. The separate texture workload checks
`DecalMaterial.set()` by observing binding and blending on a recording driver.

`GLOnlyTextureData`, `TextureData`, `GLTexture` and `Texture` in the same
1.14.2 sources use the installed GL driver. The adapter reuses the live
service slots and existing filter, format and wrap enums. Probes compare
exact upload arguments, handle lifetime and state changes, including
forced and redundant changes. They exercise interface calls through typed
references as well as concrete data operations. The driver advertises no
anisotropic extension. These checks do not cover managed textures, pixmaps,
image decoding, a GPU or drawing.

The `TextureRegion` and `Sprite` pixel rectangle tests use those textures to
check exact integer extents, signed scrolling, UVs, one-pixel insets, tile
order and truncated edges. The two four-number forms overlap at integral
UVs. The binding supports pixel rectangles and leaves the float overloads
untested. Sprite vertex UVs use the input coordinates before region inset.

The Apache-2.0 `PolygonRegion.java` and `PolygonSprite.java` from the same
release distinguish live points and indices from UVs calculated once at
construction. Reuse the module's sine table, sprite transforms, packed color
and bounds code for variable vertex counts. Compare both cached and dirty
transform paths. Copying a sprite packs the destination's current color
before copying the source tint. These fixtures inspect vertices without drawing.

For `NinePatch.java` and `Sprite.java` in the Apache-2.0 sources, use the
existing region geometry, packed color and angle routines. The slot order
starts at the top left but submission starts at the bottom left. Compare
sparse regions, flipped Y, the single-axis collapse rules and half-texel
insets for linearly filtered stretches. A `Batch` recorder copies the actual
vertex array on submission so subsequent alpha restoration cannot change the
observation. It also captures the texture, offset and count. No GPU results
or `Batch` implementation are credited for these calls.

The 1.14.2 Apache-2.0 `Image`, `BaseDrawable`, `NinePatchDrawable`,
`SpriteDrawable` and `TextureRegionDrawable` sources specify which sizes
are copied and which are reset from the source. Compare the actual batch
arguments after tinting, scaling and rotating. Check both the class and
interface relationships with accepted and rejected values and mutations
through a widened reference.

For `graphics/glutils/ShaderProgram.java` from the same sources, keep GL20
as the boundary. The JVM runs the upstream class with the pinned native
library. A recording driver answers stage and link status queries, exposes
active symbols and records arguments. Compare error paths, cached locations,
managed program lifetime and scalar, array, vector and matrix submissions.
This exercises the wrapper without crediting GLSL execution or GPU behavior.

The 1.14.2 Apache-2.0 `MeshBuilder.java` and `MeshPartBuilder.java` use
interleaved floats and unsigned short indices stored in Java shorts. Reuse
the module's primitive arrays, layouts, colors, matrices, vectors, bounds
and mesh parts. Test calls through the concrete builder and the typed
interface. Compare capacity errors, copied ranges, transformed data and
part boundaries. Whole-array additions preserve unused vertices. Ranged
additions keep the first occurrence of each referenced vertex. No GPU
buffer, mesh upload or draw is credited.

The same release's Apache-2.0 `graphics/g3d/utils/shapebuilders` sources
specify winding, texture coordinates, orientation and normal transforms.
Build patches, boxes, spheres, circles, ellipses, cylinders, cones, arrows and
capsules through `MeshPartBuilder` using the existing vectors and trigonometry.
Compare the resulting vertex channels, indices and counts against libGDX
through both builder types and the static helpers. Omit the two all-numeric
11-argument ellipse variants on each surface. After numeric conversion the
adapter cannot distinguish an integral angle from a division count.

Reference sources reviewed (Apache-2.0):

- [Matrix3](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Matrix3.java)
- [Affine2](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Affine2.java)
- [Vector2](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Vector2.java)
- [Vector3](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Vector3.java)
- [Rectangle](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Rectangle.java)
- [Intersector](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Intersector.java)
- [VertexAttributes](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/graphics/VertexAttributes.java)
- [IntArray](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/IntArray.java)
- [FloatArray](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/FloatArray.java)
- [ByteArray](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/ByteArray.java)
- [ShortArray](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/ShortArray.java)

Reuse decision: retain C99 value bindings and the existing BSD-3-Clause Ziran
vector core. Extract generic XYZ arithmetic already used by Three into the math
module, preserving its double operations and zero-normalization behavior. Both
adapters call the same primitives. libGDX float conversion, mutation, overloads,
tolerances and return conventions belong in `gdx`.

Primitive-array adapters use the existing portable runtime's array storage,
slice, search, reverse and overlap-safe copy operations. The adapter owns libGDX
capacity growth, visible size/backing storage, ordered versus unordered removal,
argument defaults and signed primitive narrowing. No external collection backend,
Java bytecode or JVM is shipped. Boolean and UTF-16 character
arrays extend the same storage adapter. Character construction, appending, ranges
and searches use the portable string core and preserve Java code-unit indices.

`arrays_cases.py` defines ordinary Java and TypeScript programs that mutate and
query the real arrays. It contains no expected-value dispatcher: expected values
come from the pinned JAR at run time. Tests cover backing-storage aliasing and
copies, growth, ordered/unordered changes, errors before mutation, stale capacity
slots and integer wraparound. Geometry probes observe vector components and all
rectangle fields after operations, plus zero and tolerance boundaries.

The default runner checks Java and TypeScript on the ZX interpreter, native,
and Chromium hosts, plus the
portable JavaScript runtime when a web build picks it. It builds each frontend once into an image and
packages that same image for the extra hosts; it rejects changed image bytes and
incomplete output. `--zx-only` is a development check and cannot produce a
published suite report. Passing rows describe the tested inputs, not complete
Java/JAR binary compatibility, rendering or platform APIs.

The `gl` entry exposes the numeric token contracts declared by GL20, GL30,
GL31 and GL32, including inherited values. Tokens were extracted from the same
pinned JAR, and each exact preexisting field ID is compared independently against
the JAR on every required host. These checks establish numeric value compatibility;
they do not establish GL function calls, draw behavior, graphics context creation
or any renderer support. Field and method counts are reported separately.


The deterministic MathUtils adapter preserves the pinned lookup indexing,
polynomial coefficients, float boundaries, angle wrapping and Java integer
conversion rules. Its approximation details are upstream API semantics;
generic trigonometry and arithmetic use portable C99 math operations. Random
state APIs remain unsupported. Circle/ellipse positions and grid operations
reuse the shared vector primitives and bytes' portable IEEE-754 conversions.

The expanded groups were reviewed against the official
[1.14.2 source artifact](https://repo.maven.apache.org/maven2/com/badlogicgames/gdx/gdx/1.14.2/gdx-1.14.2-sources.jar):
`Array`, `BooleanArray`, `CharArray`, the six `ObjectMap`/`IntMap` primitive
variants, `Color`, `Input.Keys`, `Align`, `Version`, `VertexAttribute`, model data,
`BitmapFont.Glyph`, socket hints and the selected Scene2D style records. All are
Apache-2.0. Reuse keeps storage, slicing, iteration, sorting, UTF-16 units and
byte packing in the existing portable core. Java hashes, float boundaries,
capacity rules, enum identity and copy ownership remain adapter contracts.
The source artifact is research input only; applications ship the C99 adapter.

Names-only JSON fixtures select existing inventory IDs. Expected values are
always produced by the independently pinned JAR at run time. Collection probes
mutate real backing storage and compare lookup/equality and iterator invalidation.
Color probes compare actual component state, copy independence and exact packed
values. Record probes mutate fields and distinguish shared drawables from copied
colors and nested styles. The existing record fields hold a live `Quaternion`
on `ModelNode` and a jagged integer array on `ModelNodePart`. Use the math
module entry and frontend arrays to verify mutations through both aliases,
including row replacement. The `ArrayMap` probes also exercise bone transforms through `ModelNodePart`.
Vertex probes compare layout keys, type sizes, aliases,
copy offset reset and Java string hashing. Exercise `VertexAttributes` with
mixed component widths, repeated usage flags and sparse texture and bone
indices. Compare byte strides, four-byte offsets, packed masks, alias-sensitive
equality, reverse attribute ordering and the first-read cache for unit counts.
Check cursor invalidation, independent allocation, exhaustion and rejected
removal. Static token and enum checks compare
values and identity, and do not establish rendering or networking support.

`JavaText.java` is an ordinary Java frontend control, independent of libGDX. It
checks UTF-16 string length/character promotion, CharSequence dispatch and overloads,
array default values under a shadowing `Array` class, and bounds exceptions against
the JDK. These language controls add no libGDX inventory members.

Text inputs cross the existing `zxv_to_string` boundary before UTF-16 access,
as required by the C99 module guide. Lua byte strings keep their binary meaning
outside that boundary. `LuaBytes.lua` compares ordinary byte length, invalid
bytes, nil arguments and table identity with LuaJIT; it adds no API members.
The runner accepts `--lua-reference` (or `ZIRAN_LUAJIT_REFERENCE`) and records
the LuaJIT 2.1 version and executable SHA-256. The reference used here is Debian
`luajit=2.1.0+openresty20250117-2`, reporting `LuaJIT 2.1.1737090214`;
its executable SHA-256 is
`6a5696ec27a635cf2a8e97f16055bbfe221e73e20d90f1f61664406a6ce8a172`.
This reference is a test dependency, independent of the SDK runtime.
Style copy dispatch uses record identity, preserving Drawable aliases when a
dynamic frontend omits trailing nullable arguments.

Full runs capture the actual coverage input hashes before execution and require
the same hashes afterward. The standalone JSON retains that capture so the
same measured cases can populate a focused site report without rerunning or
changing case IDs. A changed input rejects the measurement.

The interpolation probes compare all 44 preset fields by evaluating each curve
on both sides of its midpoint and at the endpoints. They check alias identity,
custom constructors, invalid counts, changes to caller-owned bounce arrays,
range mapping and mutations returned by `Vector2` and `Vector3`. The abstract
constructor and unprobed class declarations still count as untested.

The Apache-2.0 [Interpolation.java](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Interpolation.java)
source in the 1.14.2 source JAR specifies the polynomial coefficients, bounce
tables, float boundaries and elastic phases. The C99 adapter reuses the existing
`MathUtils` sine index and portable math core for roots and powers. Generic
libm functions alone do not implement the table indexing or those presets.
The vector adapters reuse their existing linear interpolation paths.

The statistics adapters follow the Apache-2.0 `WindowedMean.java` and
`FloatCounter.java` from the same source JAR. Portable ZX arrays and C99 math
provide sample storage and square roots. The adapter preserves upstream float
accumulation order, delayed reporting, mutable counter fields and the positive
`Float.MIN_NORMAL` starting bound for the maximum. Cases compare wrapped and
partial samples, reset, copied output, invalid sizes and disabled windows.

The Apache-2.0 `com/badlogic/gdx/utils/Bits.java` in the same source JAR
uses a Java `long[]`. The portable adapter stores each nonzero 32-bit half in
an existing ZX map to preserve every bit without converting a 64-bit mask to a
floating-point value. It tracks the upstream array capacity in 64-bit words.
Probes compare integer results exactly, including searches across word boundaries,
copy isolation, aliasing, null arguments, growth during union, and the upstream
hash exception when the logical length equals the allocated bit count.

`Vector2.java` and `Vector3.java` from the pinned Apache-2.0 source JAR define
the shared axis objects, float component assignments, static geometry methods,
`idt`, `equals` and the integer hash. The adapters use the existing portable
vector math, numeric field accessors and IEEE-754 representation from
`modules/bytes`. The tests write a value just outside binary32's consecutive
integer range to every component, compare every axis coordinate and identity,
and mutate constructor and setter input arrays to verify independent storage.

The Apache-2.0 `com/badlogic/gdx/utils/Queue.java` from the 1.14.2 source JAR
specifies a circular array, logical indexing, value and identity comparisons,
and an alternating iterator pair. The adapter uses portable arrays and their
overlap-safe `copyWithin` operation, plus the map adapter's Java equality and
hash functions. The probes exercise wrapped and full queues, growth and clear,
null entries, invalid indices, independent iterators, nested invalidation and
removal during traversal. They leave both typed-storage constructors untested.

The 1.14.2 `CharArray.java` case-insensitive comparisons apply one-unit
uppercase and lowercase conversions to the query only. Exercise repeated
matches, supplementary pairs, accented letters and non-expanding sharp s.
Compare padded integers within the portable exact range, including the
special `Integer.MIN_VALUE` branch. Single-argument numeric appends and
both `char,char` and `char,int` separator disambiguation require Java
overload information. Compare joins with arrays, GDX iterables and live
iterators, checking that a consumed cursor stays exhausted.

`CharArray.java` delegates Unicode traversal to Java `Character`. The portable
adapter reuses `modules/text/ziran_text.h` for pair recognition, joining and
encoding. The adapter enforces libGDX range bounds and uses the existing array
capacity and append methods. Tests compare exact code point indices and output
each resulting UTF-16 unit as a number so embedded line feeds, null characters
and isolated surrogates survive the line-based reference protocol. Replacement,
insertion, reversal and deletion reuse the existing character buffer, portable
array copy operations and `zx_text_is_pair`. Range drains compare the returned
count, destination contents and remaining units.

## Collision primitives

The libGDX 1.14.2 [collision package](https://github.com/libgdx/libgdx/tree/1.14.2/gdx/src/com/badlogic/gdx/math/collision)
(Apache-2.0) defines `Sphere`, `Segment`, `Ray` and `BoundingBox`. Use the existing
GDX Vector3 adapter, `modules/math/ziran_vector3.h` and binary32 value accessors.
`modules/three/spatial.c` binds a different object model. In particular libGDX
copies input vectors, normalizes ray directions, excludes tangent spheres and
caches box centers and dimensions until `update()`. The JAR exercises these
semantics independently of the ZX adapter. `Plane.java` distinguishes normalized
constructors from mutable setters and returns the existing `PlaneSide` enum in
`contracts.c`. The suite leaves unsupported list, oriented box
and string overloads in the inventory.

## Transform composition

The `Affine2` and `Matrix3` probes use the same pinned upstream sources. The
existing `ziran_linalg.h` works on row-major complex doubles and `ziran_math.h`
uses 4×4 double matrices. Neither preserves the binary32 rounding or storage
layout of these transforms. `ziran_matrix3.h` shares value-free C99 products,
inverses, rotations and point transforms across the adapters. The libGDX layer
handles `val` aliasing, sequential `setToProduct` writes, singular-matrix errors
and the choice between lookup-table and trigonometric rotation angles.

## 3D transformations

The 1.14.2 `Matrix4`, `Matrix3`, `Affine2`, `Vector3`, `Ray` and `BoundingBox`
sources in the pinned Apache-2.0 source artifact define the memory layout and
mutation contracts. Reuse `ziran_matrix3.h` for the 3D basis and its transposed
product. The GDX adapter selects the fourth column for translations and handles
Java's float arrays and live aliases. `Matrix3.set(Matrix4)` takes the upper-left
block while `Affine2.set(Matrix4)` takes the fourth column. The reference also
subtracts `M03` from all three axes in `Vector3.untransform`. The probes use
unequal translations and distinguish a box transforming its original corners
from a box extending itself through its changing bounds.

## Quaternion rotations

[Quaternion.java](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Quaternion.java)
and Matrix4 in the same source archive define the multiplication order, axis
normalization, gimbal thresholds and float rounding. The shared C99 header
`modules/math/ziran_quaternion.h` owns Hamilton products, conjugation, vector
transformation and the two matrix conversions. Three's animation blend uses
double precision and normalizes its output. libGDX uses a separate linear
branch near parallel orientations and accumulates weighted powers for arrays.
The adapter implements those rules, mutable output fields, row normalization
and Java's printed binary32 values. The probes compare returned objects, all
components, partial destination writes, aliasing, signed zero, exponent
thresholds, and rotations around each of the three half-turn axes. They leave
the standalone type declaration outside the tested member IDs.

## Packed Matrix4 vectors

The five-argument `mulVec`, `prj` and `rot` methods on the JVM are native.
`NativeReference.java` loads the host library from the pinned 1.14.2
`gdx-platform-1.14.2-natives-desktop.jar` archive (SHA-256
`f4847981d27c6524a30f5665036ec8c11f48c8eda7610bb63f742de95ffe1970`) and calls
the same `Reference.main` that ZX compiles. Only the core JAR supplies the
inventory. The checked strided ranges are in bounds, with sentinel values
outside the transformed triples. The single-vector Java overloads also check
short inputs. ZX calls the existing portable vector transform for each triple.

## Matrix products and formatting

The 1.14.2 `Matrix4` implementation evaluates the determinant in single
precision. Grouping the terms into smaller determinants can change the result
under cancellation. The shared math header evaluates the permutation terms in
column order and computes the inverse from signed minors. Tests use both
multiplication orders, aliased inputs, general projective matrices and singular
transforms. `toNormalMatrix()` clears translation even if the inverse fails.

The string probes compare individual rows to keep the line-oriented harness
unambiguous. `Matrix4` alone adds a final newline. The pinned `Affine2` prints
`[0.0|0.0|0.1]` as its last row, independently of its mathematical action.

## Vector directions and text

`Vector3.rotate` takes the angle first for scalar arguments and the axis first
for vector arguments. Both paths use the same axis-angle rotation as `Matrix4`.
Spherical coordinates use the indexed sine approximation in `MathUtils`.
The interpolation probes include antipodal inputs, zero length and extrapolation.
`Vector2` and `Vector3` parse all coordinates before mutating the receiver.
The reference tests cover decimal and hexadecimal exponents, Java suffixes,
signed zero, special values and malformed final coordinates.

## Four-dimensional vectors

[Vector4.java](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Vector4.java)
uses component ratios for `isOnLine`. The fixture checks every mask of zero
coordinates, then changes the fourth coordinate to test the decision again.
Other probes distinguish copies from shared values, check the sign of zero
in comparisons and hashes, and inspect all four coordinates after mutation.

## Seeded streams and directions

[RandomXS128.java](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/RandomXS128.java)
uses the upper bits for floats and doubles. Its byte method fills the array
in reverse order, starting a new draw after eight bytes. The probes inspect
eleven signed bytes, compare integer outputs exactly, and check that rejecting
a nonpositive bound leaves the stream unchanged. The no-argument constructor
is tested by range and the singleton bound, without comparing unrelated seeds.

Each direction probe reseeds `MathUtils.random`. It checks the receiver,
individual components, length and the next draw. In four dimensions the next
draw also checks how many pairs the polar rejection loop consumed. No result
from the Java reference is supplied to either client as an input.

`Array` and seven primitive array classes use the same generator for `random()`
and `shuffle()`. Check empty, singleton and longer arrays. Compare each active
slot, an unused slot with a sentinel, storage identity and the next stream draw.
The singleton shuffle consumes a draw even though the permutation cannot change.

## Camera visibility and oriented boxes

The JVM uses the pinned native projection library for `Frustum.update`.
Compare each of the eight corners and all six plane equations after identity,
translation with nonuniform scaling and inverse perspective transforms. Check
contact at the clipping boundaries and distinguish side-only sphere tests.

The oriented-box probes check copied constructor inputs, the eight output
vectors, retained vertex references, transformed containment, intersection,
contact, and singular transforms. The upstream sources are
[Frustum.java](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Frustum.java)
and [OrientedBoundingBox.java](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/collision/OrientedBoundingBox.java).

## Long arrays and array text

[LongArray.java](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/LongArray.java)
folds the high and low halves of each long into the ordered hash. Check values
above 32 bits with the same low word, signed sort order, copying, mutation,
removal, and the exact Java frontend limit of 2⁵³ − 1. Larger values are outside
the frontend's numeric domain. Arithmetic uses unsigned 64-bit values for Java
wraparound before checking whether the signed result is representable. An
empty `LongArray.pop()` checks size before the decrement. The other numeric
arrays decrement size before the failed access. Check the state after both.

`MathUtils.clamp(long,long,long)` reuses the existing comparisons on unrounded
inputs. Probe adjacent values beyond 32 bits, both exact endpoints, and reversed
bounds. Compare each integer exactly, even when the client prints an exponent.

The string probes check empty arrays, a truncated array with unused storage,
null and empty separators, UTF-16 elements, signed zero and a subnormal float.
The adapter reuses the queue's portable join and the vector float formatter.

## Polygon, polyline and geometry utilities

The Apache-2.0 references are libGDX 1.14.2
[Polygon](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Polygon.java),
[Polyline](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Polyline.java)
and [GeometryUtils](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/GeometryUtils.java).
The C99 physics implementation in `modules/math/geometry.c` works in double
precision on bounded convex hulls. The new BSD-3-Clause `ziran_polygon.h`
accumulates single-precision edge moments and horizontal crossings for arbitrary
vertex counts, including concave shapes. It also supplies barycentric weights,
triangle metrics and quadratic roots. It uses only C99 scalar math. No additional
library or host allocation is needed. Both the polygon and static utility calls
use this core. The adapter supplies the existing degree lookup, mutable ZX
vertices, output vectors, rectangle identity and libGDX cache invalidation.

Check both windings, degenerate shapes, boundary crossings, vector reuse and
nonzero offsets. In 1.14.2, reversing a subrange subtracts the absolute vertex
index from the last x index. Inspect the prefix and suffix as well as the range.
After a shrink, the polyline can retain a larger world buffer. Its cached lengths
survive vertex replacement until explicitly invalidated. Also check short inputs,
odd vertex counts, near-collinear triangles and linear, repeated or absent roots.

Keep the projection and line-crossing calculations in the shared
`ziran_polygon.h` header. The adapter selects parameter bounds and the
single-precision normalization order used for circle tangencies. It also
owns optional outputs, libGDX collection traversal and overload dispatch.

Compare 2D `Intersector` calls with both scalar and vector arguments. Test
endpoint hits, parallel lines, coincident points, unchanged outputs on misses,
polygon subranges and transformed edges. The polygon point test counts crossings
to the left including the upper endpoint. `intersectLinePolygon` bounds only
the input line parameter. `intersectSegmentPolygon` bounds both parameters.

## Weighted sampling

The reference is libGDX 1.14.2
[CumulativeDistribution](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/CumulativeDistribution.java)
under Apache-2.0. `modules/math/random.h` generates random values and `sum.h`
accumulates exact binary64 sums. This class needs ordered binary32 rounding
for both passes. `ziran_distribution.h` supplies a BSD-3-Clause C99 streaming
sum and a search bracket that works on noncontiguous data. The GDX adapter
stores references and weights, handles backing-array bounds and uses the same
seedable `MathUtils.random` as vectors and arrays. It selects the lower end of
the current search bracket on an exact tie or unordered comparison, as in the JVM.

Verify repeated and zero weights, boundary probabilities, stale frequencies,
reference identity, clearing, resizing, seeded draws and the following RNG state.
Numeric `setInterval` arguments address an index. The object overload is tested
with distinct vectors of equal value, repeated references, missing keys and null.

## Iterator reuse and entry formatting

The Apache-2.0 reference implementations are the libGDX 1.14.2
[Array](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/Array.java),
[Queue](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/Queue.java),
[Collections](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/Collections.java)
and [ObjectMap](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/ObjectMap.java).
The queue cursor already handled indexed removal, resetting and invalidation.
Share it with arrays through their existing `get` and `removeIndex` operations.
The map projections keep their own traversal rules but use the same two-slot
cache. Independently allocated iterators leave the cached pair intact. Test
identity after three acquisitions, invalidation, denied removal, reordering,
null entries, and appending after acquisition. For all six map kinds check both
allocation policies and the entry string using the existing float formatter.

## Sorting and ranked selection

The Apache-2.0 references are libGDX 1.14.2
[Sort](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/Sort.java),
[Select](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/Select.java)
and [QuickSelect](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/QuickSelect.java).
Use the existing portable array sort and copy the requested range back to the
same storage. `Array.sort`, `Sort` and ranked selection share comparator calls.
The order left by the JVM's median-of-three partition is observable, including
ties. Implement that partition iteratively in the adapter with constant auxiliary
storage. The min and max shortcuts apply only to `Select` and the array methods.
Check ascending and descending comparators, ties, one-based ranks, empty ranges,
invalid bounds and the entire backing array after selection, including a sentinel
beyond the active prefix.

## Sorted integer keys

[SortedIntList](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/SortedIntList.java)
uses public mutable nodes and a single cached iterator. The Apache-2.0 source
and JVM tests show why a map keyed by an immutable copy of the index would
lose behavior. Keep links on portable records and reuse cleared nodes from a
portable array in reverse order. Removal through the cursor leaves that node
out of the pool. Check signed extremes, insertion before and between nodes,
replacements returning null, direct writes to node fields and cursor identity
under both allocation policies. The Java inner iterator constructor and its
explicit reset are outside the measured cases.

## Primitive long queues

The 1.14.2 [LongQueue](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/LongQueue.java)
uses the same circular storage and logical index operations as `Queue`.
Reuse the adapter's queue and the portable core's array moves, plus the
`LongArray` exact input conversion and upper/lower word fold. The Apache-2.0
reference adds each folded word times 31 to the hash, so reordering affects
equality but leaves the hash unchanged. Check wrapped, full and resized queues,
repeated keys, empty-state errors, exact large integers and numeric text.

## Long map keys and values

The libGDX 1.14.2 Apache-2.0 sources for
[LongMap](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/LongMap.java)
and [ObjectLongMap](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/ObjectLongMap.java)
use the same projections as `IntMap` and `ObjectIntMap`. Reuse the portable
map, cached iterators and `LongArray` conversion. Keep exact numeric keys and
values through lookup, increment and removal. Only the hash sum truncates to
32 bits. Compare values sharing the same low word and inspect projected arrays
without depending on hash order. Capacity hints, table layout and multi-entry
map text remain outside these probes.

## Text modes on existing enum values

The 1.14.2 Apache-2.0 sources for
[Justify](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/Justify.java)
and [JsonWriter.OutputType](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/JsonWriter.java)
attach behavior to the actual enum values. Extend the existing enum objects so
`values()` and `valueOf()` keep identity. Justification tests distinguish an
ASCII space from nonbreaking spaces and other code points. The writer's minimal
syntax is specific to libGDX. Use portable string scanning and joining for its
small character classes, comment delimiters, identifier rules and escapes.
Quoted output is a text comparison, including leading and trailing spaces.
Boxed Java characters and distinguishing integer-valued doubles from integers
at the object boundary remain outside the supported input set.

### Iteration across mutations

Reviewed [SnapshotArray](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/SnapshotArray.java),
[DelayedRemovalArray](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/DelayedRemovalArray.java)
and their inherited `Array.removeAll` loop. Reuse the existing generic array,
iterator and seeded shuffle implementations. Keep copy-on-write, recycling and
deferred index removal in the libGDX adapter. These policies depend on the exact
operations overridden in each subclass and the nesting of `begin` and `end`.
The Java class-token and ArraySupplier constructors need separate runtime support.

### Sets and their iterators

Compared [ObjectSet](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/ObjectSet.java),
[IntSet](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/IntSet.java)
and [LongSet](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/LongSet.java)
with the portable Set operations used in `modules/javascript/collections.c`.
Use shared Set storage and reuse the existing map key projections for cursor
invalidation, removal and output arrays. Preserve primitive zero precedence,
Java equality and each class's distinct hash and bulk-add return contract.
Compare unordered results by membership or sorted contents. Explicit table
resizing and the object iterator's same-named `hasNext` field need separate
support and remain outside the executable comparisons.

### Insertion order

[OrderedMap](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/OrderedMap.java)
and [OrderedSet](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/OrderedSet.java)
expose a live `Array` for reordering. Reuse the existing object map, set,
array and cached cursor implementations. The adapter must read keys from that
array during traversal even when a caller reverses the array or updates a
value after acquiring a cursor. Check iterator removal at each position and
compare map formatting through the inherited ObjectMap overloads.

### Pooled list traversal

[`PooledLinkedList`](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/PooledLinkedList.java)
keeps the current item separate from the next item to visit. Reuse the
portable record links and array pool operations from `SortedIntList`. This
list needs a bounded free list, two traversal directions and constant-time
removal at either end. An active cursor can observe item reuse after
`removeLast`. Compare that behavior with a disabled, full and non-full pool.
The upstream `clear` loop stops on a null payload even if more items follow.

### Array-backed maps

[`ArrayMap`](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/utils/ArrayMap.java)
uses two parallel arrays. A hash map would lose duplicate entries and break
writes through the exposed arrays. Reuse the adapter's portable array storage,
object equality and hash operations, entry records and seeded shuffle draws.
Check first-match updates and removals separately from last-match lookup.
Read capacities using `ArrayMap<Object, Object>` so Java can inspect the actual
`Object[]` buffers without an implicit cast to another array class. Exercise
key and value cursors through their public constructors. The same-named
`keys()` and `values()` methods require separate dispatch from array fields.

### Shape and counter text

The pinned 1.14.2 sources for Rectangle, Circle, Ellipse, GridPoint2,
GridPoint3 and FloatCounter specify distinct delimiters and field order.
Reuse the adapter's binary32 formatter and vector component parser. Rectangle
parses all four fields before assigning any of them. Check valid, nonfinite
and malformed input against the JVM, including the receiver after failure.
Grid points use decimal integers and spaces after commas. Counter output
reads the live public fields, including reset extrema and partial windows.

### Graphics enum metadata

The 1.14.2 Texture, Cubemap, ShapeRenderer and PixmapPackerIO sources store
filter, wrap, face, primitive and extension metadata directly on enum values.
Use the existing enum factory for identity, ordering, lookup and cloned arrays.
Match numeric constants against `gl.c` and check every variant against the JVM.
These operations require no graphics context. Face vectors and their accessors
remain separate from face indices and GL targets.

### Cubemap face vectors

`Cubemap.java` in the same source JAR gives each face distinct mutable `up`
and `direction` Vector3 instances. Its getters call `out.set(source)`. Use
the existing Vector3 constructor and preserve reference identity. Exercise
all six orientations, null output, mutation through an alias and independent
copies. Share the Vector3 value implementation through a C99 header. Importing
the vector module from contracts would create a cycle via PlaneSide.

### Pixmap formats and HTTP status values

The pinned `Pixmap.java` and `Gdx2DPixmap.java` distinguish enum ordinals,
pixel formats, GL layout and element types. Intensity encodes as Alpha.
Reuse the contract enum factory, keep a single conversion table for both
classes, and compare the GL constants with `gl.c`. These static conversions
perform no pixel allocation or GPU work. `HttpStatus.java` stores the supplied
signed integer unchanged, including codes outside the predefined constants.

### Glyph kerning and model mesh identity

The pinned Apache-2.0 `BitmapFont.java` stores a public, replaceable array
of 128 nullable pages. Each allocated page holds 512 signed bytes. Reuse the
portable arrays, `gdx_field_number` for Java byte narrowing and `zxv_char` for
the UTF-16 glyph ID. A font renderer would obscure page allocation and aliasing.
`ModelData.java` compares the current IDs of existing meshes in insertion order.
Use the existing libGDX Array and retain the actual mesh. An index keyed at
insertion would miss ID edits through the caller's reference.

### Map layers and tiled cells

The Apache-2.0 sources `MapLayer.java` and `TiledMapTileLayer.java` in
libGDX 1.14.2 define layer state without a renderer. Reuse `color.c` for tint
copies and multiplication, portable value references for cells and parents,
and the existing enum constants for rotations. Store only occupied columns
and cells. Both negative and upper bounds are checked before indexing.
Opacity and combined tint follow parents immediately. Render offsets instead
refresh both axes together on invalidation, recomputing ancestors even when
an ancestor has cached its previous position. No host tile loader is involved.

### Static tiles and mutable texture regions

`StaticTiledMapTile.java` and `TextureRegion.java` in the same Apache-2.0
sources separate a region's coordinates from its image. Use the existing
`game.c` Texture dimensions and direct references. A static tile copy retains
its ID and region but resets offsets and blend mode. The region's UV setters
write the coordinate before dereferencing the texture for the pixel extent,
so that write remains observable on an untextured region even if the setter
throws. Test this with the upstream empty constructor. No host GL context or
substitute texture is needed to compare those operations.

### Map metadata and object collections

The 1.14.2 Apache-2.0 sources `MapProperties.java`, `MapObject.java`,
`MapObjects.java`, `MapLayers.java` and `MapGroupLayer.java` delegate storage
to ObjectMap and Array. Use `collections.c` for their iterators, identity
search, indexed removal and map equality. Name queries scan the live entries
in order and may encounter duplicates. A MapObject retains the supplied color,
whereas a layer copies it. Tile copies duplicate existing properties shallowly
and share an existing object collection, but preserve lazy allocation when a
collection has never been requested. Group invalidation visits children.
Recomputing a child's offsets must not invalidate its siblings.

### Shape, text and texture map objects

The Apache-2.0 `maps/objects` classes in libGDX 1.14.2 own geometry or
retain caller-provided references. Construct the existing portable Rectangle,
Vector2, Polygon, Polyline, Circle and Ellipse values. Text bounds read through
the same Rectangle that callers can mutate. Forward the empty vertex arrays
used by the two default path constructors to the existing minimum-point checks.
Keep text formatting and texture placement in the adapter. These classes do
not render fonts or decode images.

### Tile sets

`TiledMapTileSet.java` and `TiledMapTileSets.java` in the pinned Apache-2.0
sources use an IntMap and an ordered Array. A tile's lookup key is independent
of its own mutable ID. Duplicate set names resolve from the front, while tile
lookups resolve from the back and skip null values. Reuse the portable IntMap,
Array, property map and index/identity removal operations. Keep this order
observable when a set or individual tile is removed.

### Map ownership and selection

`Map`, `TiledMap`, `MapObjects` and `MapLayers` in the pinned Apache-2.0
sources retain layer, property and tile-set identity. A base map leaves its
contents intact on disposal. A tiled map walks the current resource array in
order on every call. The probes use nested tiled maps and real pooled Array
iterators to observe traversal before and after a failing element.

Both `getByType` overloads clear the output before scanning the input by
index. Preserve duplicate entries, ordering and object identity. Java passes
the imported class's binary name through the class literal. Other clients use
the corresponding constructor. Check the base types and all supported object
and layer subtypes, including empty selections and reused output arrays.

### Scaling and LZMA state transitions

The pinned `utils/Scaling.java` compares height-to-width ratios in single
precision. The direction of the comparison determines which axis limits a fit
or fill. All nine modes write to one shared vector. Exercise this alias across
modes, a copied result, zero dimensions, aspect-ratio ties and the binary32
integer precision boundary.

`utils/compression/lzma/Base.java` defines twelve integer states. Check every
state for the four update operations and literal classification. Exercise the
length mapping at its subtraction and saturation boundaries, including signed
32-bit overflow. These checks cover the state functions only.

### Scene2D actors and events

The 1.14.2 `Actor`, `Group`, `Event` and `InputEvent` sources (Apache-2.0)
define the reference behavior. Use the existing portable `SnapshotArray` for
ordered children, `Color` for mutable tints and the shared enum implementation
for event types. Keep actor references live across frontend record conversion.
The adapter applies the reference float operations around the actor origin.
Generic double-precision rotation would round at different points and miss
the unit-scale translation path.

The focused `scene` workload and aggregate suite use the same helpers. They
exercise parent changes, ordered hit tests, nested coordinate transfers,
mutable output identity and the distinction between freshly constructed and
reset input events. Every expectation comes from the pinned JVM library.
Rendering, window focus, event dispatch and Stage ownership are outside these
probes. The inventory retains those members as untested.

## Scene2D actions

The action adapter follows libGDX 1.14.2 `Action`, `TemporalAction`, `Actions`
and the actor and group update loops (Apache-2.0). It reuses the portable
interpolation curves, color operations and snapshot arrays. Each group ticks
its children from a snapshot so removing a child during a tick preserves the
order of the remaining updates. Action factories keep separate pools by type
and reset released instances before reuse. The JVM probes check identity on
reuse, relative and absolute motion, float rounding, ordering, targeting and
completion across multiple ticks. They do not exercise rendering or events
from a window system.

## Scene2D constraints

The Apache-2.0 libGDX 1.14.2 `Value`, `Value.Fixed` and `Cell` implementations
provide the reference. The JVM initializes `Gdx.files` with `HeadlessFiles`
from the matching Maven backend because `Cell.defaults()` uses that service
as its cache key. The backend is checksum-pinned in `run.py` and used only
by the reference. The core inventory still comes from the original core JAR.

Reuse the existing float formatter, bound actor accessors and portable records.
Store each constraint as a value object so a percentage observes later changes
to the actor. The probes compare identity, cached integer boundaries, sizing,
spacing, padding, alignment, growth and reset behavior. The separate table
workload compares actual child bounds with libGDX 1.14.2 `Table` at three
sizes, including a table smaller than its minimum. It exercises spanning,
uniform and expanding cells, collapsed spacing, background-derived padding,
row lookup, integer rounding, actor replacement and implicit row boundaries.
Debug checks observe settings and colors. Drawing remains unmeasured.

## Scene2D widgets and containers

The JVM reference uses `Widget`, `WidgetGroup` and `Container` from the same
Apache-2.0 libGDX 1.14.2 core JAR. The portable implementation builds on the
actor hierarchy and the value constraints shared with `Cell`. It preserves
actor identity in typed Java arrays using the module's existing Java type
markers. A container reuses its own child-relative culling rectangle.

The probes check deferred validation, propagation to ancestors and descendants,
child ownership, layout rounding, padding from a drawable, clipping and culling.
Drawing a widget or its background still requires rendering tests.

The 1.14.2 `HorizontalGroup` and `VerticalGroup` sources use the same sizing
rules with different line origins and directions. Both adapters share line
measurement and placement. The JVM probes compare cached sizes, line breaks,
reverse ordering, per-line alignment, sizing limits and child validation.

## Scene2D scrolling

The `ScrollPane` workload uses the upstream 1.14.2 headless application for
`GestureDetector` and `Timer.Task`. The JVM loads the pinned desktop library
by absolute path once and disables automatic extraction of a second copy. No
render loop runs. The Java source compiled for ZX is the same client executed
by the JVM. The TypeScript program uses the same event sequences and deltas.

The probes vary background insets, scrollbar sizes and positions, content
sizes, culling, percentages, forced and disabled axes, and visible bounds.
They dispatch wheel, knob and single-pointer pan events. Timed probes start
flings with explicit velocities so the input device clock does not affect
results. They measure overscroll, clamping, recovery and visual offsets.
No draw, stage focus or multi-touch result is inferred from these checks.

## Scene2D event dispatch

`Actor`, `Group`, `InputListener`, `ClickListener` and `DragListener` in the
1.14.2 core JAR define the capture order, listener identity, pointer ownership,
tap square boundaries and stage-to-local coordinate changes. The tests send
real `InputEvent` instances with touch focus disabled when no Stage is present.
Click checks use negative and long intervals to keep the results independent of
the speed of the runner. No window input or drawing is inferred.

## Asset parameters and environment lighting

The loader parameter classes in `assets.loaders`, `TextureAtlas.TextureAtlasData`,
`PixmapPacker`, `DefaultShader.Config` and `Graphics.BufferFormat` are the sources
for configuration defaults and field ownership. Atlas lookups exercise duplicate
names, UTF-8 strings, missing entries and mismatched arrays. The checks never
load textures or award credit for GPU objects.

The 1.14.2 `graphics.g3d.environment` classes define light setters, direction
normalization, target vectors, directional accumulation and attenuation. The
reference also checks the partial write when `SphericalHarmonics.set` receives
an `AmbientCubemap` with only 18 coefficients.

## Particle editor settings

`graphics.g2d.ParticleEmitter` and its nested value classes define the curve
interpolation and copying rules. Tests compare seeded ranges, shared gradient
storage, in-place edits, independent emitter copies, size and motion transforms,
axis flipping and completion flags. These probes do not simulate or draw sprites.

## JSON values

The reference is `utils.JsonValue` from 1.14.2. Probes inspect both ends of
linked child lists after edits, parent identity, copy ownership, iterator state,
name lookup, default values and serialization in all three output modes.
The upstream boolean array conversion treats numeric zero as true, while
scalar conversion treats zero as false. Both paths run against the JAR.
Field probes cover the fields alone, leaving the same-named methods uncredited.

## XML elements

`utils.XmlReader.Element` defines lazy collection allocation, child replacement,
parent links and depth-first searches. The reference distinguishes a never-used
child collection from one emptied by removal. It also checks attribute precedence,
text conversion errors and indentation. The cases build trees in memory and
claim no XML parser or file I/O coverage.

## Interface calls

The JVM and TypeScript clients hold `Vector2` and `Vector3` instances through
`Vector<T>` references. Mutating calls check the returned identity and each
component. Scene2D probes use a `Container` through `Layout` and a `BaseDrawable`
through `Drawable`, observing child bounds, invalidation, padding and minimum
size. Interface declarations and drawing receive no credit from these tests.

## Native input configuration

`input.NativeInputConfiguration` supplies the defaults, fluent setters and
validation conditions. The clients attach their own text buffer, validator and
close callback. Only the default callback supplied by libGDX earns a callback
method probe. Invalid configurations check the exception class and message.
These cases do not launch a software keyboard.

## 3D material attributes

`graphics.g3d.Attribute` registers aliases in class initialization order. The
clients look up constant aliases both before and after the first type access,
then check single and mixed masks. Color factories and copy constructors check
channel ownership. Scalar, blending and depth cases cover constructor defaults,
field mutation, hash codes and ordering, including the float tolerance and
reverse opacity order. The probes exercise material data without a GL context.


Light attribute probes preserve object identity across a copy and clear the
original array to check independent storage. For objects with JVM identity
hashes, only hash agreement across copies is compared. Descriptor probes
exercise unbound textures with real sampler enums, UV transforms and region
assignment. No GL handles, upload, rendering or bound-texture hashes are
inferred from these results.

## Attribute collections

`Attributes` keeps its entries sorted by type. The probes use reverse and mixed
orders, replacement, combined masks, class-token and output-array lookup, and
comparison with and without values. Material copies preserve the ID and own
new attributes. Environment probes add and remove individual, duplicate and
mixed lights, checking the mask after the last light leaves each group.

## Model parts

`MeshPartBuilder.VertexInfo` resets channel values while retaining presence
flags. Setting a single null channel clears only its flag. Interpolation checks
both present and absent targets. `MeshPart` copies bounds by value, and the
`Renderable` and `NodePart` clients check separately which references are
retained. Animation probes check keyframe time and value ownership. All mesh
references here are unbound. Buffer upload and drawing remain untested.

## Model hierarchy

`model.Node` and `Model` use real parent and child links, typed bone arrays,
quaternions and matrices. The clients reparent existing children, reject
cycles, check recursive and case-sensitive searches, and compare local, world
and bone transforms after scaling and translation. Bounds checks use disabled
parts and empty models. They do not count mesh geometry. The model manages
one client disposable twice and checks that each disposal visits it once.
`probes.SortedNodes` isolates the other `Node` import used by `SortedIntList`.

## Model instances

`ModelInstance` selects roots by ID or extracts a subtree. The constructor
probes compare local and global translations when merging the parent or
node transform. Two parts with the same material test sharing inside an
instance and independence from the source model. Animation probes check
node identity, track arrays, individual keyframes and their values separately.
`getAnimation` defaults to case-sensitive lookup on instances. The renderable
probes inspect draw inputs without allocating a GPU mesh or issuing a draw.

## Cameras

The camera probes compare both projection types with the JVM using the
pinned desktop natives for matrix inversion. They inspect transformed axes,
viewport coordinates, matrix elements and frustum planes before and after
`update(false)` and `update()`. `viewport_cases.py` also exercises full-screen overloads,
viewport bounds, both coordinate origins, reusable picking rays, gutters and
transformed clipping rectangles. The 1.14.2 `Viewport`, `ScalingViewport`,
`ExtendViewport`, `ScreenViewport`, `ScissorStack` and `HdpiUtils` sources
define rounding, extension limits, intersection rules and GL call order.

The JDK fixture uses a 640 by 360 headless graphics service with a 1280 by
540 back buffer. The ZX host receives those dimensions through its frame API.
The same GL commands and arguments must reach each recording endpoint. No pixels
are rendered. A concrete Java subclass with no overrides exercises the abstract
base viewport. TypeScript constructs the bound base directly. The standalone
100 by 50 fit example unprojects (100, 260) to (25, 9.999999046325684) on the
pinned JVM, including its single-precision rounding.

## Paths, controls and data exchange

The 1.14.2 `Bezier`, `CatmullRomSpline` and `BSpline` sources define the
polynomial weights, span selection and nearest-point projections. The
geometry entry applies these weights with the supplied vector's own methods.
It uses the existing libGDX array adapter for control points and knots. This
keeps vector type, output identity and mutation visible to callers. Tests
exercise both the concrete classes and the generic `Path` interface.

`Stack` and `ProgressBar` reuse the Scene2D widget, event and interpolation
code. The cases check invalidation, constraints from mixed children, step
rounding, range changes and interrupted animations. They run without drawing.

`InputMultiplexer` uses the existing snapshot array. `InputEventQueue` stores
event arguments and timestamps until a drain, coalescing drags per pointer.
The recorder measures which handlers run and the arguments they receive.
`HttpRequest` and its builder use the existing map adapter for headers. The
cases examine stream identity, reset, defaults and invalid builder states
without sending requests or installing a network backend.

`Base64Coder` reuses the shared text module's Unicode rules, including UTF-16
pairs and UTF-8 sequence bounds. Invalid byte sequences are compared with
Java's string conversion. `JsonString` and `JsonWriter` use `OutputType` for
quoting and exercise nesting, raw fragments, sink replacement and errors.
Java numeric subtype information is unavailable for `setQuoteLongValues`,
so neither overload is claimed. No external implementation was vendored.

The profiling cases use the Apache-2.0 libGDX 1.14.2 `GLInterceptor` and
`GL20Interceptor` through `GL32Interceptor` as the reference. `gl_calls.json`
records the method signatures of the four GL interfaces independently of the
C implementation. A caller-supplied driver records arguments, return values
and error queries. The JVM compiles the Java recorder with the reference
client. ZX uses the typed recorder in the test-only `probes` namespace.
The comparison covers forwarding, errors, resets and `FloatCounter` vertex
statistics. The separate `GLProfiler` cases invoke each interface overload
through the installed `Gdx.gl20` to `Gdx.gl32` aliases, then check a second
call, state after removal, receiver identity and return values. No rendering,
GPU context or declaration credit is inferred.

The 1.14.2 `GLProfiler` and `GLErrorListener` sources define version selection,
slot updates and error reporting. The JVM uses a subclass of the pinned
headless `MockGraphics` with independent GL slots. The ZX client exercises the
portable `game.c` service, including null slots and availability changes.
`GL30Interceptor` inherits directly from `GLInterceptor`, so disabling a GL30
or later profiler on this provider leaves its GL20 slot unchanged. The adapter
reuses the existing interception table and `FloatCounter` and passes the GL
method name directly to the logging listener. No driver was vendored.

The Scene2D `Image` and `SplitPane` cases measure layout on real actors and
containers, including minimum size conflicts and input events sent through
`Actor.fire`. `Selection` uses `OrderedSet` and a listener that cancels change
events. The tests compare iteration order, rollback and last-selected values.
The reference uses toggle mode so it can run without a keyboard provider.
No drawing, skin or keyboard coverage is inferred from these observations.

The `Sprite` cases follow libGDX 1.14.2 `Sprite.java` and the packed color
rules in `NumberUtils.java` (Apache-2.0). They observe the same vertex array
before and after changes and compare rotated bounds, copied tint state and
UV permutations. Unique coordinates written directly to the four corners
make flips and rotations observable without a texture or a renderer.

The `QuadTreeFloat` cases compare the public storage, child geometry,
iteration order and query output against libGDX 1.14.2. A custom root still
obtains children with the default capacity from the shared pool. Coincident
points exercise growth at the depth limit. Radius and nearest queries include
points on quadrant edges, duplicate coordinates and distant empty searches.

The `BinaryHeap` cases check min and max ordering against the pinned Java
class, including equal priorities, node identity, replacement in either
direction, index maintenance after removal, hashing and float text. The Java
client imports `BinaryHeap.Node` in a separate helper to avoid a collision
with model and sorted-list nodes in the aggregate program.

The 3D particle cases follow the 1.14.2 `graphics.g3d.particles.values`
classes, including `MeshSpawnShapeValue.Triangle` (Apache-2.0). Both particle
families use `particle_values.h` for ranges, interpolation and copies. The 3D
classes have public active and timeline fields, distinct gradient scratch
storage and an output-offset overload. Shape sampling reuses the portable
vector helpers and the existing MathUtils generator and trigonometric lookup.
Tests compare seeded positions, stream advancement, zero dimensions, active
offsets, copies and relative ranges. Mesh extraction, rendering and JSON
serialization need separate tests. The Java probe class uses its own imports
to distinguish these types from the 2D emitter's nested classes.

### Bitmap fonts and texture atlases

The Apache-2.0 sources `BitmapFont.java`, `BitmapFontCache.java`, `GlyphLayout.java`,
`Colors.java` and `TextureAtlas.java` in libGDX 1.14.2 define how supplied glyphs,
colors and texture pages interact. The adapter reuses the existing `Glyph`
kerning pages, `Array`, `FloatArray`, `IntArray`, `ObjectMap`, `ObjectSet` and
`Color`. `value.h` shares the packed color conversion with the font cache.
A layout keeps one color index across all runs. Each texture page stores its
own quads, so a draw range must translate those indices to page offsets.
`TextureTrace` records the actual `Batch.draw` arrays, offsets and lengths.

`AtlasRegion` reuses `TextureRegion` for texture coordinates. `AtlasSprite`
uses `Sprite` for the packed quad and converts the image origin and trim
offsets when the caller moves, flips, rotates or resizes it. Split and padding
metadata feed the existing `NinePatch` constructor. The probes compare
in-memory pages, aliasing, UV clipping, ownership and disposal. They provide
no evidence for file parsing, decoding, rasterization or GPU throughput.

### JSON layout

The string-producing `JsonValue.prettyPrint` overloads in libGDX 1.14.2 use
flatness and numeric content to decide when to wrap. The portable formatter
walks the linked children in `json_tree.h` and reuses scalar conversion and
`OutputType` quoting. Tests retain newlines and tabs as visible delimiters
and compare nested nodes, named scalars and each output type. They do not
cover the `java.io.Writer` overload.

### Mesh handoff

`MeshBuilder.java` and `MeshPart.java` in libGDX 1.14.2 distinguish raw array
appends from indexed source meshes. Mesh inputs reuse the builder's index
remapping and transforms. Supplying a `VertexArray` mesh to `end` exercises
layout checks, capacity checks and part assignment without a GL allocation.
`MeshPart.update` shares the existing mesh bounds calculation. The probes use
both builder interfaces and compare remapped indices and interleaved floats,
including repeated indices and an unused source vertex.

### Math, color and camera identity

The public classes in libGDX 1.14.2 use ordinary Java class identity. The
`Interpolation` hierarchy in particular makes `Bounce` and `BounceIn`
subclasses of `BounceOut`, while `SwingIn` and `SwingOut` extend the base
class directly. The adapter attaches the existing class registry markers
where each object is created, including copies and built-in curves. The
`math-types` workload widens each value, rejects an unrelated instance,
recovers a typed alias and observes a mutation or curve calculation. It also
compares fresh reflective construction, class names and assignability to
the JVM. It gives no credit for a name or declaration alone.

### 3D intersection queries

The Apache-2.0 `Intersector.java` in the pinned 1.14.2 source archive defines
line, segment and ray parameter ranges, including their different coplanar
cases. `geometry.c` reuses the portable `ziran_vector3.h` arithmetic, the
adapter's float dot product and vector accessors, and the existing bounding
box and frustum methods. The fast box query uses the box's cached dimensions.
The precise query examines its current faces. The oriented overload projects
onto the transform columns. The frustum query checks corners in both directions.

The `ray-queries` workload compares flags, parameters, hit coordinates, fresh
and untouched outputs, parallel and coplanar rays, nearest triangles in packed
and indexed buffers, malformed lengths and touching volumes. The `clipping`
workload passes a Java `List<Vector3>` and a typed array of points in the
TypeScript client to the same nearest-triangle routine. None of these checks
requires a rendering backend.

### Clipping and triangle output

The 1.14.2 `Intersector` source orders separating axes by the second polygon
first, preserves the first axis on ties and uses absolute indices modulo the
slice count. The adapter reuses the polygon core's edge crossings and segment
projection, the existing point-in-polygon scanline rule, and the Java float
formatter. Clip output uses the transformed vertices and reuses an existing
array of matching length. The upstream split operation leaves the unused
parts of its buffers in place. Cases exercise winding order, separation
depth, stored normals, containment and disjoint polygons, shared edges,
triangle attributes on both sides of a plane and a second split into the
same buffers. The two result types are checked through typed aliases and
foreign objects. `Intersector` itself has a private constructor. Its probe
checks positive and negative assignability, rejects an unrelated instance,
requires construction to fail and invokes the side test.

The bounding box tests compare the list overload with upstream extrema and
chain identity, then check translated, rotated and scaled oriented boxes.
The implementation extends the existing points loop and delegates containment
to the same point test for all eight transformed vertices.

### Pool ownership and reuse

In 1.14.2 `Pool.freeAll` skips null entries, leaves the source array intact
and updates the high-water mark after the loop. Both returning and discarding
an object reset `Poolable` instances. `PoolManager.addPool` stores the new
registration before reporting a duplicate. Its `clear` method clears the
registered pools and preserves the mapping. The `pools` workload compares
identity, mutations, free counts and reset state with the upstream JVM. It
uses typed suppliers, registered constructors and actual glyph runs and layouts.
The abstract `Pool` constructors remain outside the exercised set.

### Integer grid lines and ordered polygon output

The 1.14.2 `Bresenham2` advances the minor axis only when the doubled
error exceeds the major span. Each two- or four-argument call frees the
previous points before regenerating the same output array. The six-argument
overload appends to its caller's array. Tests compare the order in all eight
octants, axis-aligned lines, a single point, object reuse and pool ownership.

`ConvexHull` orders equal X coordinates according to the Y direction and
tracks original offsets through its partitioning step. For unsorted slices,
indices refer to the slice. Presorted inputs retain absolute indices.
`EarClippingTriangulator` normalizes winding and tests non-convex vertices
against the candidate triangle. The `point-sets` workload compares complete
ordered outputs for raw arrays, primitive collections and slices, including
concave, collinear and repeated vertices. It checks instance-local buffer
reuse and the index-count limit against the pinned JVM.

### Tiled image layers and tile objects

The Apache-2.0 libGDX 1.14.2 classes `TiledMapImageLayer` and
`TiledMapTileMapObject` reuse `MapLayer` and `TextureMapObject`. The C99
adapter reuses those constructors, `TextureRegion` copying and flipping,
map property accessors and the shared type registry. No new image loader or
host dependency is needed. The layer recognizes Alpha, LuminanceAlpha,
RGBA4444 and RGBA8888 on construction. The tests use a real GL-only texture
with the existing headless GL recorder, replace its region and check that
transparency stays cached. Tile tests observe raw UVs, source isolation,
superclass filtering, typed interface calls and mutation through aliases.
Rendering and file loading remain unmeasured.

Scene2D action checks follow the Apache-2.0 libGDX 1.14.2 `scene2d/actions`
hierarchy. Direct constructors and pooled factories share `scene_action_new`,
so the adapter attaches the existing C99 class registry markers there. Probes
reject another action class and change the target through a widened alias.

`RepeatAction` follows the 1.14.2 JVM delegate bytecode. The existing portable
composition code owns child attachment, restart and pool release. Repeat counts
advance at child completion, with `finish()` taking effect at that boundary.
The Scene2D constructor exposes the existing `FOREVER` value for Java and TS.

The 1.14.2 `AddListenerAction` and `RemoveListenerAction` invoke the existing
actor listener lists, including the capture list. Their reset clears the listener
and retains capture. `LayoutAction` uses the existing Layout marker and widget
validation state. Tests check rejected targets, cancellation of validation and
listener placement on a target distinct from the actor driving the action.

The 1.14.2 `FocusListener.FocusEvent` bytecode calls the base event reset and
clears the related actor. The adapter reuses the shared event state and enum
implementation. The comparisons observe retained focus and type along with
cleared cancellation, target and related actor for both keyboard and scroll.

`CountdownEventAction` uses the shared `ClassReflection.isInstance` and actor
listener dispatch. The pinned `EventAction` and its listener bytecode show that
restart clears active and result while preserving the subclass count. Probes
vary both the accepted and delivered classes, activation and target attachment.

The range selection probes drive the upstream 1.14.2 `ArraySelection` with
a key-state input trace. The JVM input proxy supplies the pressed-key state.
ZX receives the same transitions through the game host. Both run their own
modifier logic, selection changes, event cancellation and validation against
a live array. `UIUtils` needs `gdx-jnigen-loader` 2.5.2 from the upstream POM.
The loader is checksum-pinned and excluded from the core inventory.

Button behavior follows the 1.14.2 Scene2D `Button` source (Apache-2.0).
The C implementation reuses Table measurement, ClickListener hit testing and
shared ChangeEvent dispatch. The JVM and ZX traces exercise both programmatic
changes and actual pointer down/up pairs, including cancellation, release
outside the actor, disabled state and preferred sizes after a drawable edit.

The `ButtonGroup` probes check the constructor's temporary zero minimum,
changes to live libGDX arrays, removal versus clearing, and the ordering of
checked buttons under minimum, maximum and replacement rules. ZX uses the
existing C99 Array module and routes group changes through Button.setChecked.

Touchpad uses the same Widget validation, InputListener dispatch and change
event path. The 1.14.2 Touchpad source defines separate touch, dead-zone and
knob circles. The JVM and ZX receive stage coordinates via Actor.fire and
render real TextureRegionDrawables into the existing recording Batch.

`Stage(Viewport, Batch)` uses libGDX's existing viewport and batch fixtures.
The JVM owns the stage, root group and focus events. ZX shares the C99 Group,
Event and viewport implementations. Compare root replacement, focus gain and
loss cancellation, subtree removal, listeners and local/screen coordinates.
Actor and Group share their public member declarations so the recursive
Stage.getRoot and Actor.getStage types expose the entire actor API.

Stage input checks use actual actor hit tests and ClickListener capture,
including two simultaneous pointers, releases outside the viewport, selective
cancellation and focus removal by listener, actor, target, pointer and button.
Both implementations deliver keyboard and scroll events to focused actors or
the root. ZX uses the existing SnapshotArray for concurrent focus removal.

Stage.act compares explicit deltas and the 1/30 second cap using the ViewTrace
clock. A scoped desktop ApplicationType drives hover updates as actors move.
The batch fixture exposes its identity transform for viewport scissor checks.
A touchpad nested in the stage distinguishes circular from rectangular hits.

The UIUtils input probes compare integer classification with independent
left, right, middle, Alt and Shift press/release traces. The JVM input proxy
keeps raw key and mouse states separate. ZX tracks simultaneous mouse buttons
in the game host and exposes them to the Scene2D input queries. Each platform flag is checked against
the JVM loader or the executing ZX process host, so a web target can differ
from the reference OS. The macOS Command mapping needs a macOS check.

Skin probes use the 1.14.2 resource registry and real widget constructors.
ZX reuses ObjectMap for both the type index and live per-type resource maps.
The comparisons distinguish implicit concrete types from explicit interfaces,
identity from equal colors, and default orientation styles from named styles.
They also exercise style changes through Styleable and reflection and compare
all six drawable dimensions after scaling.
The existing TextureTrace supplies the GL context for atlas import, contiguous
indexed region sequences, and texture-to-region caching. The two child Button
constructors differ in whether the selected skin stays attached to the table.

Skin drawable comparisons reuse TextureTrace and the existing Sprite,
TextureRegion, AtlasSprite and NinePatch implementations. They check named
Table backgrounds and Image sizing, distinguish packed regions with and
without split metadata, and compare all six copy and tint overloads after
mutating the original drawable.

TiledDrawable reuses TextureRegionDrawable and the Batch recorder. Compare
ordered draws with positions and UVs rounded to four decimals, draw tint and
restored color for seven alignments, small centered crops and scaled tiles.
The 1.14.2 NumberUtils float probes exercise libGDX's lossy alpha expansion
and raw words using the same IEEE-754 helpers as Sprite. The two long/double
conversions are outside this comparison.

RunnableAction follows the 1.14.2 action lifecycle and reuses the Scene2D
factory pools. A named Runnable moves an actor so repeated direct calls,
act-once behavior, restart, callback replacement and detachment can be
compared on both frontends without Java lambda syntax.

ImageButton uses Button's listener and table, a fit-scaled Image and an actual
Cell. Probe each constructor and compare cell layout, content ownership, names,
invalid styles and disabled, checked, hovered, pressed and focused states.
Drawable selection follows the 1.14.2 Button and ImageButton source.

Slider extends the ProgressBar value and change-event path with an InputListener.
Compare touch and mouse events fired on horizontal and vertical sliders, pointer
ownership, button filtering, inverse interpolation, threshold ties, both overloads
for snap values and Shift bypass using the same KeyTrace as ArraySelection.

Label uses the existing CharArray, GlyphLayout, BitmapFontCache, Skin and
Widget implementations. The 1.14.2 JVM comparison reuses bitmap_cases' glyphs,
kerning and texture. Measure single lines, multiple lines, wrapping, ellipsis,
background insets and font-scale restoration. Check Batch positions, color
bits and vertex counts as well as Table's four text overloads.

TextButton, ImageTextButton and CheckBox reuse Button, Label, Image and Table.
Compare their child actors, cell constraints, replacement labels, preferred
sizes and style changes against 1.14.2. CheckBox does not retain the Skin.
ButtonGroup's name lookup uses the first matching TextButton, including
CheckBox and excluding ImageTextButton even when its caption matches.

List shares GlyphLayout, BitmapFont, ArraySelection and InputListener with
other widgets. Exercise both item overloads, selection validation, invalid
index messages, item boundaries with insets, pointer events and keyboard
navigation. Compare culled and aligned glyph positions and colors using the
same Batch recorder as Label.

SelectBox uses a separate List inside a ScrollPane. Compare width modes,
item synchronization, label placement and color against 1.14.2. Attach the
popup to a Stage to check positioning, scroll focus restoration, Escape,
actor removal and fade actions.

TextField editing compares the pinned JVM with ZX using the same bitmap font
and a per-case Clipboard recorder. Install it during construction and restore
the prior application before editing. Check password copy/cut restrictions,
length and glyph filtering, reversed and clamped ranges, history truncation,
undo/redo selection state and cancellation via a real ChangeEvent.

Exercise TextField key events through the default listener and Stage. Compare
focus traversal in nested groups, reverse order, hidden parents, disabled
fields, cancelled edits, the typed character and text seen by a listener.

TextField drawing uses GlyphLayout advances, bitmap vertex data, and actual
TextureRegionDrawable cursor and selection submissions. Check clipped text,
alignment, placeholder and disabled colors, password glyphs and original text.
Blink timing is not asserted by these single-frame measurements.

Container drawing logs every batch call in order: transform matrices, flushes,
tints and region bounds, followed by the scissor calls. Compare nested groups
with and without transforms, culling edges, empty and offscreen clips, button
offsets, bar rounding and scroll bar fades. ZX hosts draw continuously, so
Button does not request a frame. `drawDebug` still needs ShapeRenderer.

Tree nodes keep the hierarchy, while the actor list holds only visible rows.
Tree.Node is abstract, so both clients build a concrete TreeItem. Compare row
order after inserting, moving and removing nodes in open and closed branches,
row positions, hover rows and Shift or Control ranges across nested nodes.
`findExpandedValues` returns every expanded node in 1.14.2, not only leaves.

Window probes press every edge and corner, then drag far enough to reach the
minimum size and the stage border. Orthographic and perspective cameras keep a
window in view differently, so use both. Dialog.result is protected, so both
clients record it in a ResultDialog. Compare the focus restored after hiding,
the results from nested buttons, `cancel` and actions that finish later.
Stage.act reads Gdx.app, so probes that advance time need the desktop fixture.

`headless_audio_cases.py` exercises only the pinned `HeadlessApplication`
backend. It tests silent voice IDs, unchanged recorder buffers, empty output
lists, and music state after controls. The ZX host checks audio restoration on
disposal. These cases establish no live playback, capture, timing, routing or
completion behavior. The listener fixture separately calls a listener with a
music object and checks its identity.

Run Application and Timer probes on the pinned headless backend and on a real
ZX host. One script drives both, from create to dispose. The headless backend
calls no `resize`, so leave it out of the log. Keep timer deadlines at least 20
milliseconds apart and compare their order, not their exact time. The backend
never pauses, so there is no reference yet for `LifecycleListener.resume`.

Tooltip probes hold an application that no longer renders. Delayed work then
stays queued, and `instant` or `setInstant` shows a tooltip without waiting.

Gesture probes set the event time themselves, so velocities are exact. Only the
long press waits on a real timer. Drag probes enter through Stage input and
record every source and target callback with its local coordinates. Set the drag
time to zero or far in the future, because it is compared with the wall clock.
Edge scrolling uses equal speeds and compares where the pane stops.

Text area probes need a font with a line height, or every line is visible.
`EditTrace` holds keys down, records keyboard calls and keeps the native input
configuration. Key repeat and the blinking cursor run in a real application.
Moving the cursor in an empty text area leaves line -1 in libGDX, and asking for
its position then throws, so those probes only read the line.

### Action bases, listeners and small Scene2D types

`scene_base_cases.py` runs subclasses of the abstract action classes,
`ChangeListener`, `FocusListener`, `InputListener`, `ClickListener`,
`DragListener` and `Value` on the JVM, and compares their callbacks with ZX
objects whose methods are assigned after construction. It also covers
`Actions.ACTION_POOLS`, `Actor.POOLS`, pool error messages, the marker
interfaces, skin class tags and skin disposal.

`ScrollPane` probes press a child, pan or fling with set event times, and
check that the child receives a cancelled touch up exactly when libGDX sends
one. The pane takes velocity from `Gdx.input.getCurrentEventTime()`.

Java class literals are separate objects from the constructors a skin returns,
so the class tag probes compare types through `ClassReflection`. Mixed array
initializers cast each element because ZX Java takes the element type from the
first one. `ParticleEffectActor` and skin JSON loading are not covered.

### Shapes and debug outlines

`shape_cases.py` gives both runtimes a GL20 driver that records every call and
reads the uploaded vertices back with the layout the shader received. It prints
positions in thousandths and packed colors as integer bits. Each shape runs as
points, lines and fills, with automatic type changes and with a full buffer.
libGDX closes an offset polygon on the first point of the whole array, and ZX
does the same.

`ellipse(x, y, width, height, number)` takes a segment count. Compiled Java and
TypeScript calls carry no int or float marker, so the overload with a rotation
and no segment count cannot be told apart and stays uncovered. Pass the segment
count together with the rotation.

Debug probes call `drawDebug` on actors, groups, containers, tables and scroll
panes, and through `Stage.draw`. `Stage.debug` is static in libGDX, so the
fixture saves and restores it. A ZX stage skips the outlines when the host has
no GL20 driver. `setDebugInvisible` only stores a value, as in libGDX.

### Sprite batches

`batch_cases.py` runs `SpriteBatch`, `CpuSpriteBatch`, `PolygonSpriteBatch` and
`SpriteCache` against the same GL20 driver, and the batch interfaces through
`Batch` and `PolygonBatch` variables. It follows the uploaded indices, so every
drawn triangle shows its corners, packed color and texture position. Small
batches show where each class flushes. `new Stage()` and `new Stage(viewport)`
draw an image through a batch they own.

`PolygonSpriteBatch` draws from client memory on GL20. ZX passes the driver
`{data, position}` with the floats and a byte position, and the index array
itself. libGDX's `CpuSpriteBatch` maps a whole texture to one texel while a
transform is pending; ZX keeps that. With a GL30 driver libGDX uses a vertex
array object and ZX uses plain buffers. That path, and the two buffer types
other than `VertexArray` and `VertexBufferObject`, are not covered.

### Particle effects

`particle_effect_cases.py` seeds `MathUtils.random` and compares emitters frame by
frame: active counts, bounds, completion and the quads a `SpriteBatch` submits. Each
of its 38 emitter setups changes one feature, such as a curve, a spawn shape or a
sprite mode. Effect files are written, read back and played, including the older
layouts with a single scale section or without the later options. Numbers are
rounded before they are printed.

A timed `draw(batch, delta)` counts particles from before that frame's spawns, so it
can start more than `update(delta)` would. ZX keeps that. Loading an effect or its
images through `FileHandle` is not covered, because ZX has no `FileHandle` yet.

### Capacities, suppliers and shared pools

`container_cases.py` checks the capacity members of every hashed container, the
constructors that take an `ArraySupplier` or a class, identity keys, predicates,
`AtomicQueue`, `FlushablePool` and `Pools`. Invalid capacities compare the exception
and what the container still holds.

libGDX does not specify the order of a hashed container, so a text with several
entries is compared by its characters. Zero comes first with primitive keys, which is
compared exactly. `shrink(int)` below the current size never returns in libGDX and is
not run. ZX strings and numbers have no identity of their own, so `IdentityMap` tests
use mutable objects as keys. A ZX array has no component type: a class given to a
constructor only sets the length.

Java bindings select separate slots for same-name fields and methods. Check
`ArrayMap` cursor reuse and live backing arrays, mutable `ObjectSetIterator`
availability, predicate lookahead and cached iterator identity. CharArray probes
compare the two-character separator with the integer index form on empty and
populated arrays, including a zero default character.

### Exact predicates, octrees, animations and counters

`algorithm_cases.py` checks `ShewchukExactPredicates` with points that share a line,
plane, circle or sphere, then moves them by a few units in the last place. These
inputs reach the estimated and the full expansion sums, and the returned doubles must
match. `DelaunayTriangulator` compares index order, so equal coordinates must sort as
upstream sorts them.

Ziran's Java frontend stores overloaded methods under names such as
`intersects$$Ray$$BoundingBox`. `Octree` finds these for a Java collider, and
`BoxCollider.java` runs unchanged on both sides. Calling an overloaded method of
another Java file directly is a frontend gap, so the test calls each overload from
inside its class.

The 2D and 3D `Animation` classes share a simple name, so the 2D cases are compiled in
`FrameCases.java`. Timers check that a short wait is measured, not its exact length.
`MathUtils.random` with an int or float bound and `ScreenUtils` framebuffer reads are
not covered.

### JSON readers, events and patterns

`json_parse_cases.py` parses about 110 well-formed and broken documents, including
comments, bare names, missing commas, bad escapes and unfinished strings. It compares
the whole tree, or the error text with its line and position. The three Ragel state
tables are the upstream ones, so the parsers accept the same mistakes. A `Reader` fills
a buffer that starts at 1,024 characters and doubles; its unused end is part of the
error text, and the cases check that as well.

`JsonSkimmer` and `JsonReader` report their protected callbacks, and `JsonMatcher` runs
each pattern against each tree with every action a processor can take. A program
assigns these callbacks, because a class cannot extend a C type on ZX. The replaced
`JsonReader` callbacks cannot call the original ones.

A long beyond 2^53 keeps its spelling and type, but its number is rounded to a double.
The `JsonValue` methods that share a name with a field, such as `child()` and `size()`,
are not covered.

### Files

`file_cases.py` runs each case in its own temporary directory on both sides and prints
paths relative to it. Trees are sorted, because the system lists names in any order.
External and local files climb out of the home and working directories to reach the same
room. The exceptions compare their type and message, and the message of an I/O error
only by its type. A JVM enum hash changes between runs, so `hashCode()` compares as a
difference between two handles.

`Gdx.files` is set once a program imports `ziran/gdx/files`. The headless desktop backend
is the reference: external files start in the home directory and local ones in the
working directory. A ZX program has no classpath, so classpath files are never found.

Three things differ on purpose or by limit. Copying a file onto itself keeps its
contents, where upstream empties it. Deleting a tree removes a linked directory's link
and leaves what it points to, where upstream empties the target first. A program assigns
`read` or `write` on a `FileHandleStream`, and an assigned `write` also replaces
`write(InputStream, boolean)`. `map()` needs a mapped `ByteBuffer` and is not covered.

### XML

`xml_io_cases.py` parses about 95 documents three ways: the tree, the order of the
protected events, and a second parse with the same reader after the first one failed.
A failed parse leaves its open elements behind, and the next document then nests inside
them. Attributes print in sorted order, because upstream's hash order is not reproduced.
`XmlWriter` does not escape text on either side.

### Screens, resolvers, preferences and streams

`service_cases.py` gives both sides the same graphics object, so `Game` and
`ResolutionFileResolver` see fixed sizes. On ZX a program can put its own object in
`Gdx.graphics`, and `Game` reads it.

`Preferences` reads and writes the XML file of `java.util.Properties`; the cases compare
the written text and load several hand-written files. Keys keep insertion order, where a
JVM uses hash order, so written files hold one entry. `Gdx.app.getPreferences` keeps its
files in `~/.prefs`, as the desktop backend does, and needs `ziran/gdx/files`. A JVM
stores `3f` as `3.0` and an Integer as `3`. `put(Map)` cannot tell them apart on ZX and
stores a whole number as an integer.

A `long` beyond 2^53 is rounded by `readLong()`. The `StreamUtils` overloads that copy
into a `ByteBuffer` are not covered.

### Binary data, UBJSON and property files

`data_cases.py` compares the exact bytes that `DataOutput` and `UBJsonWriter` write.
A ZX number does not say whether a program holds an int, a float or a double.
`UBJsonWriter` therefore writes a whole number as an int, or as a long beyond 32 bits,
and any other number as a float when that keeps its value and as a double otherwise. The
JVM picks the type of the variable, so `value(2.0)` writes other bytes there and reads
back as the same number. The Java frontend retains `byte`, `short`, `char` and their
array signatures through binding selection. Check the bytes of empty arrays,
boundary values and chained writes. In 1.14.2 a scalar char uses `I` but a
packed char array uses `C`. TypeScript selects the corresponding named slots.

`UBJsonReader` closes a plain stream twice, as upstream does. `PropertiesUtils.store`
writes its date in UTC; the cases check the form of that line and not the time.

A program can create the three exception types, and `causedBy` follows the causes. What
the adapter itself throws is a plain record with the same `name`, `message` and `cause`,
without the methods.

### LZMA compression

`lzma_cases.py` compares the exact packed bytes for five kinds of data and for each
encoder setting, unpacks them again, and steps the windows, the match finder and the
range coder on their own. libGDX names a class `Encoder` and one `Decoder` in both
`compression.lzma` and `compression.rangecoder`, so ZX has them in two modules:
`ziran/gdx/compression` and `ziran/gdx/rangecoder`.

ZX reads the whole input of `Encoder.Code` before it packs. libGDX reads it in parts, so
a stream that fails late has already written output there and has written none on ZX.

libGDX does not finish when it unpacks a packed empty stream: `compress` stores no size
and no end mark for it. The cases leave that out. The fields of `BinTree` that hold its
tables are not visible on ZX.

### Runtime classes and map views

`identity_cases.py` asks `ClassReflection` for the name and nesting of about 125 classes,
and tests an object of each class against all the others, which also covers base classes
and interfaces. `Screen`, `ApplicationListener`, `InputProcessor`, `Path` and `Camera` are
known on the objects that the adapter makes. A class that a program writes itself is not
marked with the interfaces it implements, so interfaces that only programs implement, such
as `LifecycleListener`, stay uncovered.

`map_view_cases.py` makes the `Entries`, `Keys`, `Values` and `Entry` classes of the eight
maps on their own. They are members of the map class, as in Java. The Java frontend of ZX
does not compile `new ObjectMap.Entries(map)` yet, so both languages reach them through a
TypeScript helper.

### Animation and camera controllers

`controller_cases.py` plays scripts of `setAnimation`, `animate`, `queue`, `action` and
`update` calls on one model with moving, turning and growing nodes. After each step it
compares the current, queued and earlier animation and the transforms of both nodes, so
the blending, the loop counts and the order of listener calls are covered as well. Scripts
of touches, pinches, scrolls and keys drive the two camera controllers in the same way.
Their protected methods (`process`, `pinchZoom`) are only reached through these calls.

`char_stream_cases.py` uses `CharArray` as a reader and as a writer. A writer in libGDX
passes the length of a part of a text on as its end, and ZX does the same. `readFrom` for
`java.nio.CharBuffer` and the `java.io` classes themselves stay uncovered.

### Channels of 3D particles

`channel_cases.py` runs scripts on `ParallelArray` and its channels, checks the first
values of the five channel initializers, and sorts up to 64 particles by their distance.
Arrays in ZX have no component type, so a `ChannelDescriptor` names its numbers `"float"`
or `"int"` instead of `float.class`, and a supplier always makes a channel of objects.
Every channel reads its values from the first argument of `addElement`, as in libGDX,
which passes an offset that the channels ignore.

### Controllers of 3D particles

`particle3d_cases.py` builds controllers from words such as `place,size,move:tangent,model`,
seeds `MathUtils.random`, runs a script of updates, and prints every channel, the bounds
and the state of the emitter after each step. A ZX class may be made directly where
libGDX has an abstract class, so its constructors are compared with small JVM subclasses.
`ParticleController.scale` is both a field and a method: ZX gives a vector that can be
called. Billboard and point sprite batches, resource saving and `Json` are not covered.

### Direct buffers and mesh drawing

`buffer_cases.py` installs `GlTrace`, which records every GL20 and GL30 call with the
bytes of its buffers, and compares the log on the JVM and on ZX. A Java array has no
element type on ZX, so `BufferUtils.copy` into a `ByteBuffer` reads floats, or bytes in
the form that sets the limit. A typed array or a typed target buffer selects its own
type. A copy past the capacity throws; libGDX writes past the memory. A Java program on
ZX uses `var` for a buffer, or binds the `java.nio` names to `buffers.c` in its own
`java.bindings`, because the frontend does not declare those types itself.
