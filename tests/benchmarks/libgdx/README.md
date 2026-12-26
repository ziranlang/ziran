# libGDX coverage benchmarks

Run from the Ziran checkout with the coverage suite's JDK, pinned libGDX
1.14.2 reference and current checkout compiler and runner.

```sh
JAVA_TOOL_OPTIONS='-XX:ActiveProcessorCount=1 -Xmx256m' python3 -B tests/benchmarks/libgdx/benchmark.py --output "$TMPDIR/libgdx.json"
python3 -B tests/benchmarks/libgdx/benchmark.py --math-extensions --output "$TMPDIR/math-extensions.json"
```

The default workload runs every executable API probe from `tests/coverage/libgdx`.
The focused workload uses the same interpolation and counter cases with just the required
imports and helpers. Neither grants coverage credit. Untested API entries,
language controls and the Petal Catch replay are outside these timings.

The benchmark compiles the Java reference with `javac` and builds separate ZX
images from Java and TypeScript. It compares each output with the pinned JAR
using the suite's numeric tolerance before timing. Six rounds rotate the first
process. Each timed output must reproduce that engine's verified lines exactly.
The clock includes process startup, execution, printing, output collection and
exit. The ZX build times and image sizes are separate. Changed compiler, runner,
module or probe inputs invalidate the measurement.

[All executable probes](executable-probes.json) cover 5,911 cases per process.
The medians were 243.51 ms for upstream Java, 298.63 ms for Java on ZX and
315.88 ms for TypeScript on ZX. This diagnostic run limited the JDK to one
active processor and a 256 MiB heap while the host was shared. The two ZX
clients took 1.23 and 1.30 times the reference median, respectively.

[Focused samples](math-extensions.json) cover 389 cases per process on a shared
Linux host. The medians were 83.67 ms for upstream Java, 10.65 ms for Java on
ZX and 10.19 ms for TypeScript on ZX. These are diagnostic fresh-process times
under load. They do not measure individual call throughput or a quiet-host run.
