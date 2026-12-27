# libGDX coverage benchmarks

Run from the Ziran checkout with the coverage suite's JDK, pinned libGDX
1.14.2 reference and current checkout compiler and runner.

```sh
export JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=2 -Xmx768m'
python3 -B tests/benchmarks/libgdx/benchmark.py --output "$TMPDIR/executable-probes.json"
python3 -B tests/benchmarks/libgdx/benchmark.py --replay --output "$TMPDIR/replay.json"
for scope in particle-spawn geometry polygon gl gl-profile color array-extra maps object-array xml-elements interfaces input-config materials surfaces attribute-sets mesh-parts model-nodes cameras model-instances paths requests processors base64 json-output controls panels selection sprites quadtree binary-heap vertex-layouts intersections ray-queries clipping json-values records scene listeners actions layout tables scroll viewports runtime-types math-types decals textures regions tiled-images polygon-sprites nine-patch drawables shaders shader-inputs glyph-runs bitmap-fonts texture-atlas mesh-data mesh-builder assets lighting particles widgets contracts \
    math-utils math-extensions distribution bits vectors vector4 rectangle queue pools collection-types point-sets iterators array-map pooled-list ordered sets array-iteration ranking sorted-list unicode \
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

The layout, table, scrolling, viewport, texture, region, tiled image, polygon sprite,
nine-patch, atlas, bitmap font, drawable, mesh data, shader, GL profiler and aggregate workloads use the
pinned 1.14.2 headless backend and record its SHA-256. Scrolling, viewport,
mesh data, shader and aggregate references also start a headless application without
a render loop and record the desktop JNI archive used by that application.
Clipping, ray queries, Matrix4, frustum and camera references load the same archive directly.

The default workload runs every executable API probe from `tests/coverage/libgdx`.
The focused workloads split the same cases across the math, graphics,
collection and data APIs. Before running the aggregate workload, the harness
compares the two lists by owner, signature, expression and repetition count.
It rejects any missing or extra probes. `--gl` checks token values only.
`--gl-profile` measures interception with a call recorder as the driver. It
includes recorder construction, profiler installation, argument checking,
listener dispatch and removal. It performs no rendering.
`--viewports` includes camera updates, projections, picking, display scaling,
clipping and the recording of GL calls. It does not measure GPU rendering.
`--texture-atlas` measures in-memory page loading, sprite transforms, lookups and patch creation.
`--bitmap-fonts` measures layout caching and recorded batch submissions on supplied texture pages.
`--point-sets` measures grid lines, convex boundaries and ear clipping.
`--pools` measures object reuse, class registration, reset and capacity limits.
`--clipping` measures polygon clipping, separation vectors, triangle splitting and list picking.
`--ray-queries` measures 3D ray and plane queries, triangle picking and volume tests.
`--math-types` checks typed aliasing, construction and interpolation inheritance.
`--glyph-runs` measures font metrics, glyph advances and wrapping on the CPU.
`--mesh-data` measures CPU vertex arrays with interleaved texture coordinates and indexed bounds.
`--mesh-builder` covers vertex and index staging, transforms, part bounds
and primitive assembly, including planar and solid shapes, before GPU upload.
`--shader-inputs` checks shader uniform selection against the material, environment and combined attribute masks.
`--shaders` measures program management and parameter submission with a GL20
recorder, including failure paths. It does not time GPU shader execution.
`--drawables` measures Scene2D layout, tint and transformed batch submissions.
`--nine-patch` measures region slicing, layout and submission of patch and
sprite vertices. The recording batch copies each submitted array without GPU work.
`--polygon-sprites` measures UV interpolation, live vertices, color packing,
copying and transformed bounds without rasterization.
`--regions` measures pixel rectangles, sprite coordinates, scrolling and
splitting. It includes texture initialization against the same GL recorder.
`--textures` measures unmanaged GL storage, lifecycle and parameter changes,
including recording the GL calls. It measures no GPU time or pixel transfers.
`--decals` measures cached quad updates, rotation, tint packing, UV assignment,
material comparison and blend factors without a graphics context.
`--runtime-types` measures typed dispatch and reflection with primitive arrays, enums, maps,
model records, socket hints, glyphs and styles, including class mismatches and mutations through aliases.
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

All 29,114 aggregate observations matched the upstream JVM before timing.
The 69 focused workloads below contain the same probes, including repetitions.
The final row measures the game replay in checkpoints. Medians include process
startup on a shared Linux host using `openjdk 21.0.13.1 2026-11-17` with two active processors and
a 768 MiB maximum Java heap. The aggregate Java and TypeScript ZX processes took
7.24 and 7.50 times the reference median, respectively. These results measure
whole processes and do not isolate individual API calls.

| Workload | Cases | Upstream JVM (ms) | Java on ZX (ms) | TypeScript on ZX (ms) |
| --- | ---: | ---: | ---: | ---: |
| [all executable probes](executable-probes.json) | 29,114 | 291.44 | 2108.63 | 2185.22 |
| [geometry and base vectors](geometry.json) | 882 | 40.27 | 27.66 | 25.26 |
| [polygons, polylines and geometry utilities](polygon.json) | 949 | 31.67 | 23.92 | 20.88 |
| [GL constants](gl.json) | 993 | 20.52 | 4.03 | 4.01 |
| [GL profiling interceptors](gl-profile.json) | 549 | 72.98 | 50.24 | 49.34 |
| [Color](color.json) | 351 | 27.55 | 8.61 | 8.11 |
| [BooleanArray and CharArray](array-extra.json) | 99 | 29.88 | 5.76 | 5.73 |
| [maps](maps.json) | 503 | 40.58 | 14.31 | 15.39 |
| [generic arrays](object-array.json) | 80 | 33.59 | 5.57 | 5.12 |
| [XML elements, attributes and descendant lookup](xml-elements.json) | 222 | 29.97 | 23.47 | 23.10 |
| [Vector, Drawable and Layout dispatch](interfaces.json) | 553 | 49.56 | 33.87 | 35.85 |
| [Onscreen keyboard configuration and validation](input-config.json) | 94 | 25.96 | 10.43 | 9.95 |
| [3D color, scalar, blend and depth attributes](materials.json) | 327 | 31.29 | 13.68 | 13.70 |
| [3D light lists, texture descriptors, UVs and cubemaps](surfaces.json) | 225 | 31.01 | 15.24 | 15.00 |
| [Sorted attributes, material copies and environment lights](attribute-sets.json) | 175 | 31.72 | 22.85 | 23.21 |
| [Vertex interpolation, mesh parts, renderables and keyframes](mesh-parts.json) | 248 | 30.47 | 35.79 | 34.13 |
| [Model hierarchy, transforms, bones and lifecycle](model-nodes.json) | 177 | 33.83 | 67.83 | 67.56 |
| [Orthographic and perspective camera transforms](cameras.json) | 273 | 31.24 | 127.68 | 124.49 |
| [Model instance selection, animation and material ownership](model-instances.json) | 218 | 35.83 | 223.36 | 215.97 |
| [Bezier and spline paths](paths.json) | 724 | 34.76 | 130.53 | 129.97 |
| [HTTP requests and builders](requests.json) | 64 | 29.35 | 10.48 | 10.10 |
| [Input processors and event queues](processors.json) | 207 | 32.48 | 15.70 | 14.92 |
| [Base64 maps and UTF-8 strings](base64.json) | 164 | 30.35 | 12.20 | 12.46 |
| [JSON string and writer output](json-output.json) | 71 | 29.91 | 11.57 | 10.52 |
| [Scene2D stacks and progress bars](controls.json) | 211 | 39.70 | 36.92 | 36.70 |
| [Image and SplitPane layout and input](panels.json) | 379 | 40.04 | 74.17 | 76.98 |
| [Scene2D ordered selection and cancellation](selection.json) | 230 | 35.28 | 22.63 | 22.48 |
| [Sprite geometry, color and UV coordinates](sprites.json) | 432 | 28.28 | 29.90 | 29.50 |
| [Float quadtree subdivision and searches](quadtree.json) | 217 | 27.43 | 20.13 | 19.55 |
| [Binary heaps and node priorities](binary-heap.json) | 395 | 23.54 | 9.20 | 9.20 |
| [Vertex layouts and read-only iteration](vertex-layouts.json) | 193 | 22.57 | 19.43 | 18.38 |
| [2D intersections, distances and overlaps](intersections.json) | 352 | 33.89 | 19.62 | 20.22 |
| [JSON values, trees and iterators](json-values.json) | 551 | 37.44 | 35.75 | 36.24 |
| [records](records.json) | 732 | 39.38 | 61.05 | 59.69 |
| [Scene2D actors, groups and events](scene.json) | 455 | 36.12 | 45.31 | 45.48 |
| [Scene2D event dispatch and pointer gestures](listeners.json) | 185 | 34.23 | 28.70 | 28.77 |
| [Scene2D actions](actions.json) | 352 | 45.19 | 29.70 | 29.53 |
| [Scene2D values and cell constraints](layout.json) | 305 | 34.72 | 17.97 | 16.45 |
| [Loader and atlas settings](assets.json) | 281 | 27.99 | 12.11 | 11.68 |
| [Environment lights and ambient lighting](lighting.json) | 239 | 24.35 | 17.49 | 16.73 |
| [Particle editor settings and curves](particles.json) | 624 | 38.32 | 94.40 | 90.70 |
| [Scene2D widgets and containers](widgets.json) | 561 | 46.26 | 105.55 | 103.75 |
| [contracts](contracts.json) | 3,080 | 73.08 | 55.30 | 53.56 |
| [interpolation and counters](math-extensions.json) | 404 | 29.13 | 7.99 | 7.67 |
| [Bits](bits.json) | 198 | 19.85 | 6.40 | 6.06 |
| [array strings](array-text.json) | 98 | 27.14 | 5.62 | 5.43 |
| [weighted sampling](distribution.json) | 351 | 29.56 | 7.21 | 6.73 |
| [MathUtils](math-utils.json) | 257 | 23.28 | 2.35 | 2.03 |
| [primitive arrays](arrays.json) | 499 | 26.35 | 12.69 | 12.01 |
| [array sampling](array-random.json) | 264 | 36.59 | 9.38 | 10.00 |
| [seeded streams and directions](random.json) | 270 | 29.99 | 8.33 | 7.84 |
| [4D vectors](vector4.json) | 448 | 33.95 | 15.51 | 15.38 |
| [vector extensions](vectors.json) | 306 | 30.30 | 12.38 | 12.08 |
| [sorted integer lists](sorted-list.json) | 246 | 33.61 | 5.40 | 5.34 |
| [array-backed maps](array-map.json) | 409 | 53.60 | 20.67 | 22.69 |
| [pooled linked lists](pooled-list.json) | 156 | 38.96 | 4.03 | 3.68 |
| [OrderedMap and OrderedSet](ordered.json) | 246 | 38.02 | 12.52 | 12.17 |
| [ObjectSet, IntSet and LongSet](sets.json) | 465 | 43.11 | 12.07 | 10.91 |
| [SnapshotArray and DelayedRemovalArray](array-iteration.json) | 111 | 37.33 | 6.38 | 6.08 |
| [sorting and ranked selection](ranking.json) | 152 | 58.92 | 6.29 | 5.34 |
| [collection iterators](iterators.json) | 155 | 38.07 | 7.11 | 7.48 |
| [Queue and LongQueue](queue.json) | 559 | 36.46 | 12.31 | 12.38 |
| [CharArray Unicode](unicode.json) | 750 | 40.91 | 25.59 | 24.94 |
| [Rectangle](rectangle.json) | 94 | 24.66 | 7.66 | 7.04 |
| [3x3 matrices](matrix.json) | 500 | 28.88 | 14.34 | 14.32 |
| [quaternions](quaternion.json) | 806 | 31.77 | 34.38 | 33.45 |
| [4x4 matrices](matrix4.json) | 1,857 | 39.36 | 92.17 | 85.86 |
| [affine transforms](affine.json) | 469 | 27.25 | 18.99 | 18.23 |
| [frustum](frustum.json) | 375 | 33.24 | 160.46 | 164.54 |
| [collision primitives](collision.json) | 747 | 36.96 | 76.06 | 74.22 |
| [Petal Catch checkpoints](replay.json) | 54 | 24.17 | 5.80 | 5.76 |
