# libGDX coverage benchmarks

Run from the Ziran checkout with the coverage suite's JDK, pinned libGDX
1.14.2 reference and current checkout compiler and runner.

```sh
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --output "$TMPDIR/libgdx.json"
python3 -B tests/benchmarks/libgdx/benchmark.py --math-extensions --output "$TMPDIR/math-extensions.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --bits --output "$TMPDIR/bits.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --vectors --output "$TMPDIR/vectors.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --rectangle --output "$TMPDIR/rectangle.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --queue --output "$TMPDIR/queue.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --unicode --output "$TMPDIR/unicode.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --collision --output "$TMPDIR/collision.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --affine --output "$TMPDIR/affine.json"
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --matrix --output "$TMPDIR/matrix.json"
```

The default workload runs every executable API probe from `tests/coverage/libgdx`.
The focused workloads use the same math, vector, rectangle, collision, transform,
`Bits`, queue or `CharArray` cases with only their required imports and helpers.
Timing grants no coverage credit. Untested API entries, language controls and
the Petal Catch replay are outside these timings.

The benchmark compiles the Java reference with `javac` and builds separate ZX
images from Java and TypeScript. It compares each output with the pinned JAR
before timing. `Bits` integers, code point results and hash codes must match
exactly. Other numeric results use the suite's tolerance. Six rounds rotate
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

[All executable probes](executable-probes.json) cover 6,928 cases per process.
Medians were 282.69 ms for upstream Java, 297.17 ms for Java on ZX and 358.32 ms
for TypeScript on ZX. This diagnostic run limited the JDK to one active processor
and a 256 MiB heap while the host was shared. The two ZX clients took 1.05 and
1.27 times the reference median, respectively.

[Focused samples](math-extensions.json) cover 389 cases per process on a shared
Linux host. The medians were 83.67 ms for upstream Java, 10.65 ms for Java on
ZX and 10.19 ms for TypeScript on ZX. These are diagnostic fresh-process times
under load. They do not measure individual call throughput or a quiet-host run.
