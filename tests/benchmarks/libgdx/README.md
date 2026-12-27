# libGDX coverage benchmarks

Run from the Ziran checkout with the coverage suite's JDK, pinned libGDX
1.14.2 reference and current checkout compiler and runner.

```sh
export JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=2 -Xmx768m'
python3 -B tests/benchmarks/libgdx/benchmark.py --output "$TMPDIR/executable-probes.json"
python3 -B tests/benchmarks/libgdx/benchmark.py --replay --output "$TMPDIR/replay.json"
for scope in geometry polygon gl gl-profile color array-extra maps object-array xml-elements interfaces input-config materials surfaces attribute-sets mesh-parts model-nodes cameras model-instances paths requests processors base64 json-output controls panels selection sprites quadtree binary-heap vertex-layouts intersections json-values records scene listeners actions layout assets lighting particles widgets contracts \
    math-utils math-extensions distribution bits vectors vector4 rectangle queue iterators array-map pooled-list ordered sets array-iteration ranking sorted-list unicode \
    collision frustum affine matrix matrix4 quaternion random arrays array-random array-text
do
    python3 -B tests/benchmarks/libgdx/benchmark.py "--$scope" --output "$TMPDIR/$scope.json" || exit 1
done
python3 -B tests/benchmarks/libgdx/verify.py "$TMPDIR"
```

The verifier checks the complete set against the current checkout, Java version
and pinned references. It rejects missing or stale groups, changed inputs,
missing engines, incomplete rounds and medians that disagree with the samples.
The results below describe the inputs recorded in each report.

The `--layout` and aggregate workloads initialize `Gdx.files` with `HeadlessFiles`
from the pinned 1.14.2 headless backend. Both record its SHA-256 because
Scene2D cell defaults depend on the active file service.

The default workload runs every executable API probe from `tests/coverage/libgdx`.
The focused workloads split the same cases across the math, graphics,
collection and data APIs. Before running the aggregate workload, the harness
compares the two lists by owner, signature, expression and repetition count.
It rejects any missing or extra probes. `--gl` checks token values only.
`--gl-profile` measures interception with a call recorder as the driver. It
includes recorder construction and argument checking and performs no rendering.
Timing grants no coverage credit. Untested API entries and language controls
are outside these timings.

`--replay` measures the Petal Catch simulation separately from the API probes.
Java and TypeScript drive the same 540 ticks as the coverage suite. Both must
match the JVM on six fields at each of 54 checkpoints, including at least one
catch and the third miss. The replay has no renderer or frame-rate measurement.

The benchmark compiles the Java reference with `javac` and builds separate ZX
images from Java and TypeScript. It compares each output with the pinned JAR
before timing. Every integer observation must match exactly, including GL tokens,
collection values, stream draws and hash codes. The comparison accepts equivalent
numeric exponent notation but checks formatted text verbatim. Floating-point results
use the suite's tolerance. Six rounds rotate
the first process. Each timed output must reproduce that engine's verified lines exactly.
The clock includes process startup, execution, printing, output collection and
exit. The ZX build times and image sizes are separate. Changed compiler, runner,
module or probe inputs invalidate the measurement.

## Six-round results

These measurements predate the paths, requests, processors, Base64, JSON
output, controls, GL profiling, panels, selection, sprites, quadtree, binary heap,
vertex layout and intersection groups. The commands above include the new workloads.

All 24,926 aggregate observations matched the upstream JVM before timing.
The 55 focused workloads below contain the same probes, including repetitions.
The final row measures the game replay in checkpoints. Medians include process
startup on a shared Linux host using `openjdk 21.0.13.1 2026-11-17` with two active processors and
a 768 MiB maximum Java heap. The aggregate Java and TypeScript ZX processes took
5.97 and 6.74 times the reference median, respectively. These results measure
whole processes and do not isolate individual API calls.

| Workload | Cases | Upstream JVM (ms) | Java on ZX (ms) | TypeScript on ZX (ms) |
| --- | ---: | ---: | ---: | ---: |
| [all executable probes](executable-probes.json) | 24,926 | 268.26 | 1602.32 | 1808.34 |
| [geometry and base vectors](geometry.json) | 882 | 29.91 | 25.86 | 25.71 |
| [polygons, polylines and geometry utilities](polygon.json) | 949 | 30.26 | 21.84 | 21.25 |
| [GL constants](gl.json) | 993 | 28.54 | 3.84 | 3.89 |
| [Color](color.json) | 351 | 27.48 | 9.33 | 7.93 |
| [BooleanArray and CharArray](array-extra.json) | 99 | 30.87 | 5.69 | 5.70 |
| [maps](maps.json) | 503 | 37.75 | 13.66 | 13.48 |
| [generic arrays](object-array.json) | 80 | 32.74 | 4.96 | 4.78 |
| [XML elements, attributes and descendant lookup](xml-elements.json) | 222 | 32.82 | 24.33 | 24.24 |
| [Vector, Drawable and Layout dispatch](interfaces.json) | 553 | 49.27 | 33.43 | 32.49 |
| [Onscreen keyboard configuration and validation](input-config.json) | 94 | 25.17 | 10.29 | 9.99 |
| [3D color, scalar, blend and depth attributes](materials.json) | 327 | 29.59 | 13.35 | 13.13 |
| [3D light lists, texture descriptors, UVs and cubemaps](surfaces.json) | 225 | 29.80 | 15.87 | 15.62 |
| [Sorted attributes, material copies and environment lights](attribute-sets.json) | 175 | 29.84 | 23.60 | 22.09 |
| [Vertex interpolation, mesh parts, renderables and keyframes](mesh-parts.json) | 248 | 30.49 | 37.19 | 35.06 |
| [Model hierarchy, transforms, bones and lifecycle](model-nodes.json) | 177 | 33.92 | 76.22 | 76.98 |
| [Orthographic and perspective camera transforms](cameras.json) | 273 | 32.31 | 139.77 | 138.18 |
| [Model instance selection, animation and material ownership](model-instances.json) | 218 | 35.30 | 218.99 | 204.71 |
| [JSON values, trees and iterators](json-values.json) | 551 | 37.52 | 35.26 | 36.71 |
| [records](records.json) | 732 | 38.33 | 65.11 | 63.73 |
| [Scene2D actors, groups and events](scene.json) | 455 | 41.62 | 49.40 | 50.85 |
| [Scene2D event dispatch and pointer gestures](listeners.json) | 185 | 34.90 | 29.70 | 30.41 |
| [Scene2D actions](actions.json) | 352 | 43.13 | 30.53 | 31.41 |
| [Scene2D values and cell constraints](layout.json) | 305 | 33.94 | 17.08 | 16.13 |
| [Loader and atlas settings](assets.json) | 281 | 29.75 | 12.20 | 11.89 |
| [Environment lights and ambient lighting](lighting.json) | 239 | 27.01 | 18.52 | 17.58 |
| [Particle editor settings and curves](particles.json) | 624 | 48.12 | 97.22 | 91.74 |
| [Scene2D widgets and containers](widgets.json) | 561 | 54.51 | 112.68 | 108.51 |
| [contracts](contracts.json) | 3,080 | 75.43 | 58.67 | 55.67 |
| [interpolation and counters](math-extensions.json) | 404 | 31.14 | 8.55 | 8.21 |
| [Bits](bits.json) | 198 | 19.31 | 6.67 | 6.42 |
| [array strings](array-text.json) | 98 | 25.75 | 5.54 | 5.75 |
| [weighted sampling](distribution.json) | 351 | 30.67 | 7.49 | 7.97 |
| [MathUtils](math-utils.json) | 257 | 22.40 | 2.46 | 2.27 |
| [primitive arrays](arrays.json) | 499 | 29.65 | 14.78 | 12.83 |
| [array sampling](array-random.json) | 264 | 36.82 | 10.57 | 11.36 |
| [seeded streams and directions](random.json) | 270 | 35.42 | 10.12 | 9.55 |
| [4D vectors](vector4.json) | 448 | 37.15 | 18.94 | 17.22 |
| [vector extensions](vectors.json) | 306 | 34.91 | 14.77 | 13.58 |
| [sorted integer lists](sorted-list.json) | 246 | 35.68 | 5.86 | 5.16 |
| [array-backed maps](array-map.json) | 409 | 57.13 | 22.61 | 23.47 |
| [pooled linked lists](pooled-list.json) | 156 | 42.93 | 4.35 | 3.87 |
| [OrderedMap and OrderedSet](ordered.json) | 246 | 37.33 | 12.81 | 12.70 |
| [ObjectSet, IntSet and LongSet](sets.json) | 465 | 49.93 | 12.93 | 12.82 |
| [SnapshotArray and DelayedRemovalArray](array-iteration.json) | 111 | 38.91 | 6.38 | 6.14 |
| [sorting and ranked selection](ranking.json) | 152 | 51.49 | 6.55 | 5.21 |
| [collection iterators](iterators.json) | 155 | 39.47 | 7.57 | 7.58 |
| [Queue and LongQueue](queue.json) | 559 | 37.91 | 12.98 | 12.54 |
| [CharArray Unicode](unicode.json) | 750 | 40.74 | 25.86 | 25.36 |
| [Rectangle](rectangle.json) | 94 | 26.33 | 7.47 | 6.79 |
| [3x3 matrices](matrix.json) | 500 | 36.36 | 15.33 | 16.73 |
| [quaternions](quaternion.json) | 806 | 36.14 | 37.58 | 36.00 |
| [4x4 matrices](matrix4.json) | 1,857 | 39.91 | 92.01 | 87.64 |
| [affine transforms](affine.json) | 469 | 30.72 | 19.48 | 18.98 |
| [frustum](frustum.json) | 375 | 30.23 | 166.21 | 172.90 |
| [collision primitives](collision.json) | 747 | 32.93 | 72.36 | 72.28 |
| [Petal Catch checkpoints](replay.json) | 54 | 22.42 | 5.13 | 4.93 |
