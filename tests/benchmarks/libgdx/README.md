# libGDX coverage benchmarks

Run from the Ziran checkout with the coverage suite's JDK, pinned libGDX
1.14.2 reference and current checkout compiler and runner.

```sh
export JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m'
python3 -B tests/benchmarks/libgdx/benchmark.py --output "$TMPDIR/executable-probes.json"
python3 -B tests/benchmarks/libgdx/benchmark.py --replay --output "$TMPDIR/replay.json"
for scope in geometry polygon gl color array-extra maps object-array xml-elements interfaces input-config materials surfaces attribute-sets mesh-parts model-nodes cameras model-instances json-values records scene listeners actions layout assets lighting particles widgets contracts \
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
The archived runs below describe their own inputs and case counts.

The `--layout` and aggregate workloads initialize `Gdx.files` with `HeadlessFiles`
from the pinned 1.14.2 headless backend. Both record its SHA-256 because
Scene2D cell defaults depend on the active file service.

The default workload runs every executable API probe from `tests/coverage/libgdx`.
The focused workloads split the same cases across the math, graphics,
collection and data APIs. Before running the aggregate workload, the harness
compares the two lists by owner, signature, expression and repetition count.
It rejects any missing or extra probes. `--gl` checks token values only.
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

[Rectangle samples](rectangle.json) cover 62 cases per process, including tangent
circles, point arrays, failed merges and raw float comparisons. Median times on
a shared host were 30.93 ms for upstream Java, 6.87 ms for Java on ZX and
6.65 ms for TypeScript on ZX.

The following six-round runs include process startup on a shared host. Each
client matched the reference before timing. All medians are in milliseconds.

| Workload | Cases | Upstream JVM | Java on ZX | TypeScript on ZX |
| --- | ---: | ---: | ---: | ---: |
| [Collision primitives and planes](collision.json) | 743 | 37.10 | 58.03 | 58.72 |
| [Affine transforms](affine.json) | 465 | 28.87 | 18.63 | 18.65 |
| [3×3 matrices](matrix.json) | 496 | 46.81 | 14.89 | 14.01 |
| [Unicode traversal and editing](unicode.json) | 750 | 41.83 | 25.41 | 25.95 |

[Queue samples](queue.json) cover 231 cases per process, including wraparound,
growth and iterator invalidation. The median times on a shared host were 58.40 ms
for upstream Java, 11.77 ms for Java on ZX and 10.28 ms for TypeScript on ZX.

[Vector samples](vectors.json) cover 161 cases per process, including cancellation
and signed zero. Median times were 45.34 ms for upstream Java, 8.40 ms for Java
on ZX and 8.58 ms for TypeScript on ZX on a shared host with the JDK limits above.

[Bit set samples](bits.json) cover 198 cases per process. Median times were
31.08 ms for upstream Java, 8.47 ms for Java on ZX and 8.52 ms for TypeScript
on ZX on a shared host with the JDK limits shown above.

[All executable probes](executable-probes.json) cover 9,039 cases per process.
Medians were 133.42 ms for upstream Java, 288.05 ms for Java on ZX and 311.92 ms
for TypeScript on ZX. The JDK used one active processor and a 256 MiB heap on a
shared host. The Java and TypeScript ZX clients took 2.16 and 2.34 times the
reference median, respectively.

[Focused samples](math-extensions.json) cover 389 cases per process on a shared
Linux host. The medians were 83.67 ms for upstream Java, 10.65 ms for Java on
ZX and 10.19 ms for TypeScript on ZX. These are diagnostic fresh-process times
under load. They do not measure individual call throughput or a quiet-host run.
