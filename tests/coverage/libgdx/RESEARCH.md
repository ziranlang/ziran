# libGDX adapter research

The compatibility denominator is the declared public surface of libGDX core
1.14.2: 14,986 stable IDs, read by `Inventory.java` from the Maven core JAR.
The pinned JAR SHA-256 is
`a835710bb135c2c687723b9474d5620f8158af90a96e07ce492f6169d7eee8cc`.
The 20% threshold is 2,998 passing IDs. Unsupported declarations remain in the
inventory; adding probes does not add API members.

Reference sources reviewed (Apache-2.0):

- [Vector2](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Vector2.java)
- [Vector3](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Vector3.java)
- [Rectangle](https://github.com/libgdx/libgdx/blob/1.14.2/gdx/src/com/badlogic/gdx/math/Rectangle.java)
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
Java bytecode or JVM is shipped. Long and character arrays require further work;
their inventory rows remain unsupported. Randomization, string formatting
and object hashing also require their own reference probes.

`arrays_cases.py` defines ordinary Java and TypeScript programs that mutate and
query the real arrays. It contains no expected-value dispatcher: expected values
come from the pinned JAR at run time. Tests cover backing-storage aliasing and
copies, growth, ordered/unordered changes, errors before mutation, stale capacity
slots and integer wraparound. Geometry probes observe vector components and all
rectangle fields after operations, plus zero and tolerance boundaries.

The default runner checks Java and TypeScript on the ZX interpreter, native,
portable and Chromium hosts. It builds each frontend once into an image and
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
