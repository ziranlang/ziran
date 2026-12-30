# Android 17 host references

Use Google’s [SDK Sources for API 37.0 revision 2](https://dl.google.com/android/repository/source-37.0_r02.zip)
at `~/.cache/ziran/android/source-37.0_r02.zip` and the platform in
[`../pin.json`](../pin.json). The reference builder verifies both SHA-256
hashes before compilation. Use JDK 21. No source archive or Android framework
classes are distributed with the tests.

`reference.py` selects self-contained static methods and initializers by exact
line range in the pinned sources. It supplies enclosing classes and removes
parameter annotations. The executable bodies come from the archive. The three
synthetic fixtures compile separately against `android.jar`. The host JVM loads
only the generated classes and its own Java runtime. The check inspects class
origins and resolves each framework member descriptor in both sets of classes.
It never acquires a Bluetooth adapter or creates a UI.

For a standalone reference check run `python3 -m unittest discover -s tests/coverage/android/aosp`.
These host checks cover selected framework logic. They do not exercise device
services, ART, class initialization of the complete framework, or a Moto build.

`boot_dispatch.py` checks 107 public interface methods across eight types
needed during JVM startup. Android's complete source interfaces replace the
host definitions in `java.base`. Each synthetic receiver compiles against
`android.jar`. The check verifies loaded class origins, `invokeinterface`
descriptors and order, argument values, receiver state and results. Some
methods declared abstract by the SDK jar have default implementations in
Android's sources. The probes exercise the application overrides only.
These reference checks add no timed coverage on their own.

`camera_keys.py` reads 299 public metadata keys from `CameraCharacteristics`,
`CaptureRequest` and `CaptureResult`. Five synthetic callers compare each
key’s name and string representation against its Android source initializer.
The reference uses the original key constructors, type checks and accessors.
The SDK jar supplies class literals and generic signatures. The check rejects
references to Android members outside the compiled source classes and verifies
their JVM origins. No camera, native tag lookup or device data is involved.

`xml_dispatch.py` verifies 125 abstract methods on 15 Android XML classes.
Each synthetic subclass invokes its overrides through the corresponding
Android base type. The reference compiles the base classes from the pinned
sources, checks the exact `invokevirtual` instructions in each caller and
verifies JVM class origins and receiver state. The fixtures perform no XML
parsing or network access. Only the abstract declarations receive dispatch
checks. The reference run alone adds no timed coverage.

`versions.py` checks all 40 public ICU `VersionInfo` fields and 13 methods
from the pinned SDK. It retains the Android class initialization, cache,
constructors, getters and comparison logic. The diagnostic entry point and
hidden timezone lookup are excluded. The reference JVM runs with the
compiled source class and verifies that the SDK caller links every member.
The checks include alias identity, high unsigned major versions and all
five factory overloads. Regenerate the compiler's public field table with
`python3 -B tests/coverage/android/aosp/versions.py --write-header`.
The reference check alone adds no timed coverage.

`framework_dispatch.py` checks 418 abstract methods across 22 framework
classes. The reference compiles the public abstract declarations from the
pinned Android sources with their implicit or empty constructors. It omits
annotations, checked exception lists, concrete methods and unrelated state.
Synthetic callers compile separately against the SDK jar. The JVM loads the
compiled declarations ahead of the jar, which supplies signature types.
The check rejects calls to Android stub implementations and verifies each
receiver’s class origin, invocation descriptors, order and results. It never
starts a service or reads device data. Only application dispatch is tested.

`heap_buffers.py` checks 340 heap buffer and byte order methods in five
batches. It compiles the callers against `android.jar`, then against the
pinned Android implementations under distinct names so the JVM keeps its
bootstrap buffers. Both callers must invoke the exact method on the expected
line. The check verifies class origins and observes cursor state, shared
storage, typed views and byte order. It omits direct allocation and the VM’s
NIO service registration. The character string check uses a heap character
array because byte-backed string conversion requires ART native code.
These host reference checks alone add no timed coverage.

Regenerate the compiler’s camera key table from the pinned sources with
`python3 -B tests/coverage/android/aosp/camera_keys.py --write-header`.
The `camera` suite verifies the table order, generated caller hashes, key
names, string representations and class origins.

`boxed.py` verifies 164 methods and constructors on Android’s `Integer`,
`Long`, `Byte`, `Short` and `Boolean` classes. The reference uses renamed
classes so the JVM can retain its bootstrap wrappers. It removes hidden
constant descriptor APIs and makes implicit boxing and unboxing in `decode`
explicit. The check verifies the original SDK and relocated bytecode calls,
then checks the loaded class origins. It excludes system property readers.
These host reference checks alone add no timed coverage.

## Timed comparisons

From the SDK checkout, run each command separately on a quiet host.

```sh
node tests/coverage/android/aosp/measure.ts dispatch tests/benchmarks/coverage/android-aosp-dispatch.json
node tests/coverage/android/aosp/measure.ts boot_dispatch tests/benchmarks/coverage/android-aosp-boot_dispatch.json
node tests/coverage/android/aosp/measure.ts xml_dispatch tests/benchmarks/coverage/android-aosp-xml_dispatch.json
node tests/coverage/android/aosp/measure.ts framework_dispatch tests/benchmarks/coverage/android-aosp-framework_dispatch.json
node tests/coverage/android/aosp/measure.ts text_classification tests/benchmarks/coverage/android-aosp-text_classification.json
node tests/coverage/android/aosp/measure.ts text_utils tests/benchmarks/coverage/android-aosp-text_utils.json
node tests/coverage/android/aosp/measure.ts segments tests/benchmarks/coverage/android-aosp-segments.json
node tests/coverage/android/aosp/measure.ts text_boundaries tests/benchmarks/coverage/android-aosp-text_boundaries.json
node tests/coverage/android/aosp/measure.ts splitter tests/benchmarks/coverage/android-aosp-splitter.json
node tests/coverage/android/aosp/measure.ts spans tests/benchmarks/coverage/android-aosp-spans.json
node tests/coverage/android/aosp/measure.ts rfc822 tests/benchmarks/coverage/android-aosp-rfc822.json
node tests/coverage/android/aosp/measure.ts graphics_geometry tests/benchmarks/coverage/android-aosp-graphics_geometry.json
node tests/coverage/android/aosp/measure.ts float_geometry tests/benchmarks/coverage/android-aosp-float_geometry.json
node tests/coverage/android/aosp/measure.ts health_units tests/benchmarks/coverage/android-aosp-health_units.json
node tests/coverage/android/aosp/measure.ts print_attributes tests/benchmarks/coverage/android-aosp-print_attributes.json
node tests/coverage/android/aosp/measure.ts sparse_arrays tests/benchmarks/coverage/android-aosp-sparse_arrays.json
node tests/coverage/android/aosp/measure.ts sparse_objects tests/benchmarks/coverage/android-aosp-sparse_objects.json
node tests/coverage/android/aosp/measure.ts rs_vectors tests/benchmarks/coverage/android-aosp-rs_vectors.json
node tests/coverage/android/aosp/measure.ts measure_units tests/benchmarks/coverage/android-aosp-measure_units.json
node tests/coverage/android/aosp/measure.ts versions tests/benchmarks/coverage/android-aosp-versions.json
node tests/coverage/android/aosp/measure.ts camera tests/benchmarks/coverage/android-aosp-camera.json
node tests/coverage/android/aosp/measure.ts framework tests/benchmarks/coverage/android-aosp-framework.json
node tests/coverage/android/aosp/measure.ts libcore tests/benchmarks/coverage/android-aosp-libcore.json
node tests/coverage/android/aosp/measure.ts libraries tests/benchmarks/coverage/android-aosp-libraries.json
node tests/coverage/android/aosp/measure.ts utilities tests/benchmarks/coverage/android-aosp-utilities.json
node tests/coverage/android/aosp/measure.ts arithmetic tests/benchmarks/coverage/android-aosp-arithmetic.json
node tests/coverage/android/aosp/measure.ts boxed tests/benchmarks/coverage/android-aosp-boxed.json
node tests/coverage/android/aosp/measure.ts heap_buffers tests/benchmarks/coverage/android-aosp-heap_buffers.json
node tests/coverage/android/aosp/measure.ts data tests/benchmarks/coverage/android-aosp-data.json
node tests/coverage/android/aosp/measure.ts archives tests/benchmarks/coverage/android-aosp-archives.json
node tests/coverage/android/aosp/measure.ts streams tests/benchmarks/coverage/android-aosp-streams.json
node tests/coverage/android/aosp/measure.ts fields tests/benchmarks/coverage/android-aosp-fields.json
node tests/coverage/android/aosp/measure.ts types tests/benchmarks/coverage/android-aosp-types.json
node tests/coverage/android/aosp/measure.ts collections tests/benchmarks/coverage/android-aosp-collections.json
node tests/coverage/android/aosp/measure.ts exceptions tests/benchmarks/coverage/android-aosp-exceptions.json
node tests/coverage/android/aosp/measure.ts blocks tests/benchmarks/coverage/android-aosp-blocks.json
```

Each batch uses one warmup and nine rotating launch-to-exit rounds, including
stdout and excluding compilation. Every launch must reproduce the reference
bytes. The capture records the SDK hash, source archive hash when used, compiled class hashes,
ZX images, native executables, frozen compiler and runtime hashes, raw samples
and per-batch medians. The site counts the union of verified API IDs across the SDK run and the
independent comparisons listed in `website/scripts/site_android.py`. The SDK timing
table retains its own count. The download identifies the capture for each
additional entry and includes its raw results. Previously failing entries
stay failed until the main SDK check is repeated successfully.

`libcore.py` compiles complete selected Android Java library classes from the
same archive into a `java.base` patch for `libcore`. The `libraries` suite
uses separate `java.sql`, `java.desktop` and `java.xml` patches for SQL value
objects and exceptions, JavaBeans events and XML fixtures. The `utilities`
run patches `java.base` separately for arrays, collection and stream factories, concurrency, JAR attributes, print
writers, HTTP cookies, clocks, Hijrah dates and zone transitions. It matches individual synthetic Java
fixtures to public descriptors present in both the platform jar and compiled
Android classes. The disassembly must contain the requested invocation on
the corresponding output line, and the JVM must load each measured owner
from the patch. The rest of the JVM and unpatched dependencies are OpenJDK 21.
No credit goes to these dependencies. The tests exclude generated enum
`values()` and `valueOf(String)` methods already in the SDK suite.

The `arithmetic` suite covers 149 Java implementations from Android’s `Math`
and `StrictMath`. The host JVM needs `Math.ceil` before startup completes,
and Android implements it natively. The builder gives both Android classes
distinct names in `java.lang`, including their calls to each other. Native
declarations earn no credit. It disassembles the original SDK callers and
renamed reference callers, verifies each overload on the corresponding line,
and checks that both reference classes load from the patch.

The `data` suite exercises 32 `Properties` and six `CRC32C` constructors and
methods with in-memory inputs. It compiles Android’s `XMLUtils` alongside
`Properties` and gives `java.base` access to `java.xml`. The fixtures do not
load external XML or claim coverage of the helper or host XML implementation.

The `archives` suite exercises in-memory ZIP, GZIP, JAR and sequence streams
along with `DecimalStyle`. Android’s `InflaterInputStream` and `ZipInputStream`
load together because the host ZIP reader expects a different inflater field.
The patch includes Android’s `ZipPathValidator`. No archive is unpacked to disk.

The `streams` suite covers synthetic in-memory pipes, data and line readers,
character conversion, ZIP and JAR data, stream factories and atomic operations.
It compiles Android’s `BufferedReader` and `Memory` dependencies and extracts
only `throwInterruptedIoException` from `IoUtils` for the pipe classes. These
helpers receive no additional coverage credit.

The `fields` suite checks 152 object fields in four JVM modules using Android
initializers for text attributes, format fields, JAR names, socket options,
algorithm names, logging levels and XML names. It extracts the complete nested
`Field` classes from `DateFormat`, `NumberFormat` and `MessageFormat` and
removes the temporary outer classes before launch. Each batch checks field
references against `android.jar` and verifies the origin of each declaring
class. The Java descriptor manifest selects the fields and supplies no values.

The `types` suite covers 60 bootstrap types whose SDK stubs interfere with JVM
startup or patch loading. It builds the complete Android classes and compares
public modifiers with the platform jar, including nested classes. The standard
Android type probe compiles against that jar and checks class loader identity,
binary names, modifiers and null handling. Every measured type must load from
the Android source patch. These checks give no credit for methods or fields.

The `collections` suite exercises `Collections` and static chronology factories.
Both `Collections.sort` overloads depend on the app's target SDK and are excluded.
The binary searches receive presorted synthetic lists. The compiler sees the
Android `VMRuntime` declarations, and the host patch excludes that class.

The `exceptions` suite checks 382 forwarding constructors from 180 Android
classes in separate `java.base` and `java.prefs` patches. The shared
`throwables.tsv` selects signatures. Android source supplies each constructor,
and synthetic messages and causes exercise the resulting objects. The VM
retains its own `Throwable` and receives no coverage credit for it.

The `blocks` suite compiles Android’s complete `Character.UnicodeBlock` and
`Character.Subset` nested classes. The temporary enclosing class is removed
before launch so the host keeps its bootstrap `Character`. The suite also
extracts Android ICU’s `UCharacter.UnicodeBlock` declarations, initialization,
constructor and ID accessor. The probes compile against `android.jar`, read
all 339 Java and 350 ICU objects, and compare names and ICU IDs. They check
that `PRIVATE_USE` aliases `PRIVATE_USE_AREA` and that the two Cyrillic
supplement names refer to distinct objects despite sharing an ID. The builder
checks public descriptors, compiled references and class origins. It does
not exercise native ICU lookup by name or code point.

For interfaces, only static factory methods earn source credit. A virtual call
can dispatch to a different implementation even if the interface was patched.

The Android `ArraysSupport` helper has a different binary interface from the
one used to start the host JVM. The builder renames this helper and extracts
its UTF-16 accessors from the pinned Android source. The public `Arrays`
class keeps its original name and implementation. Hidden Android compatibility
APIs referenced by the internal list view are available only to javac. The
patch excludes them so an invocation requiring ART fails the run. Array
probes run in their own JVM patch because the host time-zone service loader
uses that list view internally. The other utility probes use a separate patch
in the same frozen capture.

`python3 tests/coverage/android/aosp/summary.py tests/benchmarks/coverage/android-aosp-*.json`
checks each supplied file, validates the existing full SDK benchmark against
its report, and counts distinct passing IDs across captures. It prints each
capture hash, the unverified count by kind and the remaining count across the full inventory. It writes no site files.

`python3 tests/coverage/android/aosp/profiles.py` checks ordinary JDK 21 and
Android source behavior with the current `build/ziran-compile` and
`build/ziran-run`. The `android-37.0-source` profile uses Android declaration
order for the libcore enums checked in `orders.py`. Android SAX exceptions
store a nested exception separately from the Java throwable cause. The profile
check compares both accessors and the nested message on each runtime. The separate
`android-37.0` profile continues to model the SDK jar's field order.

`python3 -B -m unittest discover -s tests/coverage/android/aosp -p test_text_utils.py`
compares 24 `TextUtils` methods under both Android profiles with API 37 source
on the host JVM. `TextOperations.java` has 46 observations. These include array and
iterable joins, null elements and delimiters, regex strings and compiled
patterns, empty input, non-ASCII fields and trailing delimiters. Regex matching
uses the host JDK for the reference. This check covers the selected patterns
and current zero-width behavior. It does not cover older Android targets or
all ICU extensions. Separate cases exercise imports, UTF-16 offsets, invalid
ranges and Android's 500-character search blocks. This fixture primes the JVM buffer
through `TextUtils.recycle`.
A native allocation or unexpected class origin fails the reference check.
The timed suite accepts only direct calls in a straight-line `main` with a
matching observation count. The validator binds the caller, descriptors and
output together and requires all four executors. Only the 20 distinct methods
in that capture can count. Auxiliary negative tests add no credit.

Before compiler `6c72ff1`, the extended caller failed to compile. The original
16 methods had only focused checks. In the [four-executor run](../../../benchmarks/coverage/android-aosp-text_utils.json),
all 46 outputs matched on each launch. With the same other captures, the
combined SDK count rose from 45,135 to 45,155 of 99,518. Median launch times
were 84.07 ms for the JVM, 16.37 ms for ZX, 384.87 ms for portable execution
and 16.69 ms for native execution. These measure the full caller, including
startup. There is no before timing for the previously uncompilable caller.

Run `python3 -B tests/benchmarks/coverage/android_text_search.py` to measure
48 alternating late hits and misses in an 8,192-character string. An optional
new output path saves all nine measured launches per implementation after
warmup. The [initial measurement](../../../benchmarks/coverage/android-text-search-before.json)
used compiler `b43cd74`. The [optimized measurement](../../../benchmarks/coverage/android-text-search.json)
used `4ff35d6`. Compare `median_ns.sdk` across files for the change to
`TextUtils.indexOf`. Within each file `scalar_over_sdk` compares an explicit
Java loop against the SDK call. Each launch must match the pinned Android
result. The timings include ZX process startup and exclude compilation.

`TextClassification.java` exercises both `isGraphic` overloads, `isDigitsOnly`
and `getCapsMode` in 30 calls. It checks mixed-script decimal digits, a
supplementary digit, graphic and invisible characters, quotes, paragraph
boundaries and dotted abbreviations. The reference compiles these four methods
and the capital flags from the pinned API 37 sources. Character categories
come from the host JDK 21. This comparison cannot establish parity with
other Unicode versions or device ICU data. Only the four invoked methods
receive credit. Inlined constants and the additional regression cases do not.

The [classification measurement](../../../benchmarks/coverage/android-aosp-text_classification.json)
matched all 30 outputs on every launch. Median times including startup were
21.88 ms on the JVM, 4.07 ms on ZX, 102.44 ms on the portable runner and
4.72 ms on native. Holding the other captures fixed, the SDK count rose from
45,155 to 45,159 of 99,518, with 54,359 untested and zero failures. For
`TextUtils`, 16 methods and the `CHAR_SEQUENCE_CREATOR` field remain untested.

Run `python3 -B tests/benchmarks/coverage/android_text_digits.py` with an optional
new result path to time 16 scans of 512 ASCII characters, alternating valid
strings with a non-digit at the final position. Each ZX launch must produce
the checksum from the Android source implementation. The measurements include
startup, exclude compilation and use nine timed launches after one warmup.
[Before](../../../benchmarks/coverage/android-text-digits-before.json) compiler
`5e962b3` looked up every character in the Unicode table. [After](../../../benchmarks/coverage/android-text-digits.json)
compiler `f11acdb` checks ASCII directly. The caller and runner hashes match.
Medians were 59.74 ms and 6.82 ms (8.75×). Shared host load varied across
runs. The ratio applies only to this ASCII workload.

## ICU measurement units

The [three unit batches](../../../benchmarks/coverage/android-aosp-measure_units.json)
read all 159 public `MeasureUnit` fields. Each read checks type, subtype, CLDR
identifier, string form and hash. Two pairs of aliases share objects, leaving
157 distinct values. The caller also checks equality with null, a different
unit and a string, then mutates a `TimeUnit.values()` array and checks the
order of a fresh one. This covers six `MeasureUnit` methods and one `TimeUnit`
method. Unit parsing, arithmetic, formatting and resource loading remain outside
these checks.

`measure_units.py` compiles the pinned initializers, constructors, factories,
cache and value methods. ICU validates the ASCII names with its range-pair
constructor and frozen BMP lookup. Only the code paths used by the two string-free
sets are included. Run `python3 -B tests/coverage/android/aosp/measure_units.py --write-header`
to regenerate the compiler table. The reference and caller compile separately.
`value_classes.py` checks the loaded classes, SDK descriptors, straight-line
bytecode and output count. No SDK stub jar is on the runtime classpath.

### Repeated unit hashes

The [unit benchmark](../../../benchmarks/coverage/android_unit_hash.py) checks
four predefined units against a checksum from the pinned Android implementation.
Run `python3 -B tests/benchmarks/coverage/android_unit_hash.py` for 2,048 calls.
For the longer workload run the following from the repository root.

```sh
python3 -B - <<'PY'
import sys, tempfile
from pathlib import Path
sys.path.insert(0, 'tests/benchmarks/coverage')
import android_unit_hash as bench
bench.COUNT = 65536
with tempfile.TemporaryDirectory() as tmp:
    print(bench.measure(Path(tmp).resolve()))
PY
```

Each recorded median includes process startup and output. All ten launches
must match, with the first excluded from timing. On the shared Linux host,
caching each immutable unit's hash reduced the median from 6.19 to 2.07 ms
for 2,048 calls and from 190.76 to 20.37 ms for 65,536 calls. The caller,
runner, SDK and Android reference hashes matched between runs. The compiler
was rebuilt in an active checkout. These measurements apply to the repeated
hash workload only and contribute no additional SDK members.

## Primitive sparse arrays

The [three sparse array batches](../../../benchmarks/coverage/android-aosp-sparse_arrays.json)
cover all 52 public constructors and methods of `SparseIntArray`,
`SparseLongArray` and `SparseBooleanArray`. The SDK callers exercise sorted
insertion, replacement, missing keys and insertion positions, first matching
values, deletion, clone independence and boolean content equality and hashing.
Each batch also runs 16 rounds of 64 out-of-order appends, deletion and lookup.
The timings include process startup, the workload and output.

`sparse_arrays.py` compiles the original Android classes, binary search,
bounds policy and primitive growth methods. JVM array allocation replaces the
ART unpadded allocation intrinsic. The tests use long values beyond 32 bits
within the exact integer range of the Java backend. `test_sparse_arrays.py`
checks both Android profiles against the same sources, including invalid
indices and negative capacities. These extra checks add no IDs.

## Object sparse arrays

The [two object batches](../../../benchmarks/coverage/android-aosp-sparse_objects.json)
exercise all 23 public members of `SparseArray<E>` and all 18 of
`LongSparseArray<E>`. The callers distinguish null values from missing keys,
compare objects by identity for lookup, clone arrays with pending deletions,
remove entries by their original indices and print self-references. They also
check int-keyed range removal, content equality and hashing. Both timed callers
catch negative capacity and four index errors and run 16 rounds of mixed
insertion, removal and lookup. Times include process launch and output.

`sparse_objects.py` compiles the pinned Android logic, including binary
search, capacity growth, deleted slot reuse and compaction. It omits the
hidden predicate and parcel adapter and uses JVM array allocation in place of
ART's unpadded allocation. Wide keys stay within the exact integer range of
the Java backend. `test_sparse_objects.py` checks invalid calls, overflow of
the removal range, shallow copies and distinct objects with equal contents.
Only SDK calls in the measured straight-line main methods contribute IDs.

## RenderScript vectors, matrix transforms and field packing

The [RenderScript batches](../../../benchmarks/coverage/android-aosp-rs_vectors.json)
compile 18 complete Android vector classes from the pinned archive. For each
width from two through four, the caller tests byte, short, int, long, float and
double components. It prints both constructors' results, writes every field
through an alias and reads it back alongside the untouched zero vector. This
covers 36 constructors and 54 fields. The SDK hides the arithmetic helpers.
No RenderScript driver or GPU executes these Java value classes.

The inputs include signed limits, longs wider than 32 bits and a value that
rounds in binary32 and stays exact in binary64. Longs stay in the exact integer
range of the Java backend. `test_rs_vectors.py` also checks qualified names,
imports and rejection of invalid arity and components. These extra checks add
no coverage credit.

Three more callers cover every public API 37 member of `Matrix2f`, `Matrix3f`
and `Matrix4f`. They print the binary32 bits of the live array after each
operation and include the return values of the two inverse methods. The JVM
runs the pinned Java sources with only the hidden `UnsupportedAppUsage` field
annotation and its import removed from `Matrix4f`.

The Java adapter uses the existing C99 Java float conversion and Math
operations. It preserves Android's order of rounding, column writes and
cofactor evaluation. The shared by-value matrix operations have different
aliasing and determinant semantics. In particular, `loadMultiply` can read
columns it just wrote when the destination aliases the left operand, while
`multiply` uses a temporary. A determinant with magnitude below `1e-6`
leaves the matrix unchanged. Separate tests check those cases, live arrays,
flattened indices, exceptions and rejected overloads.

Four `FieldPacker` callers add 80 distinct signatures, bringing these batches
to 227 members. The scalar caller covers both constructors, live backing bytes,
alignment, cursor movement, booleans, signed and unsigned integers, floats and
doubles. Each width from two through four has a caller that checks all ten
vector writes, six reverse vector reads and the corresponding matrix write
and read. They print the packed bytes before reading the values back, so a
symmetric byte-order error cannot pass a round trip unnoticed.

The JVM runs the pinned `FieldPacker` methods, original exception classes and
Java `BitSet`. The source extraction omits hidden dispatch and resize helpers,
the pointer-dependent `addObj` method and four platform log calls on invalid
unsigned inputs. `addObj` is the only untested public member. Additional JVM
comparisons cover partial writes, invalid ranges, signed zero, backing-array
aliasing, reset with existing padding and the loss of padding information when
constructing a new packer from bytes. Java long values stay between −(2⁵³−1)
and 2⁵³−1. The frontend uses the existing vector and matrix representations
and ZX `DataView` operations on signed bytes.

Each matrix caller rotates and multiplies 64 times and sums a changing column
sample. The scalar loop packs and pops an aligned record. The other packing
loops write a changing integer vector and matrix and read both in reverse.
Times are median milliseconds from process launch through output,
with one warmup and nine measured launches per executor.

| Caller | SDK members | Android source on JVM | ZX | Portable | Native |
| --- | ---: | ---: | ---: | ---: | ---: |
| Matrix2f | 14 | 20.94 | 3.64 | 77.04 | 3.63 |
| Matrix3f | 20 | 31.45 | 4.31 | 95.72 | 4.00 |
| Matrix4f | 23 | 20.55 | 4.61 | 141.00 | 4.35 |
| PackScalars | 26 | 22.42 | 4.54 | 97.14 | 4.51 |
| Pack2 | 18 | 22.81 | 5.57 | 101.31 | 4.50 |
| Pack3 | 18 | 22.77 | 6.30 | 138.19 | 5.61 |
| Pack4 | 18 | 21.96 | 7.06 | 175.24 | 6.55 |

The [paired portable runs](../../../benchmarks/coverage/android-matrix-cost.json)
vary only the loop bound and rotate launch order. Each variant matches its own
Android source output. Zero iterations retain startup, the API checks and
printing. A separate instrumented run counts calls to `java_f32` for matrix
operations and total frames for the packing callers.

| Class | 0 iterations (ms) | 64 (ms) | 256 (ms) | Extra float conversions per iteration |
| --- | ---: | ---: | ---: | ---: |
| Matrix2f | 72.47 | 74.98 | 110.66 | 12 |
| Matrix3f | 79.15 | 90.78 | 163.29 | 12 |
| Matrix4f | 100.19 | 136.67 | 242.67 | 68 |

| Caller | 0 iterations (ms) | 64 (ms) | 256 (ms) | Frames at 0 / 64 / 256 |
| --- | ---: | ---: | ---: | ---: |
| PackScalars | 66.03 | 82.01 | 143.46 | 301 / 2,029 / 7,213 |
| Pack2 | 68.01 | 98.58 | 197.67 | 479 / 3,551 / 12,767 |
| Pack3 | 72.93 | 138.16 | 326.52 | 742 / 5,350 / 19,174 |
| Pack4 | 68.81 | 189.01 | 495.48 | 1,065 / 7,721 / 27,689 |

To repeat the paired run from the repository root, supply a new output path
with `python3 -B tests/benchmarks/coverage/android_matrix_cost.py OUTPUT.json`.

### RenderScript multiplication cost

The [before and after comparison](../../../benchmarks/coverage/android-matrix-rounding.json)
uses the same 64-iteration callers as the original four-executor capture above.
The inner loop now uses ZX's built-in binary32 rounding for each product and
sum. This removes two `java_f32` calls per multiply-add and keeps the two
rounding steps. Each launch matched the pinned Android output byte for byte.

| Class | Before (ms) | After (ms) | `java_f32` calls before | Calls after |
| --- | ---: | ---: | ---: | ---: |
| Matrix2f | 72.47 | 69.78 | 3,020 | 844 |
| Matrix3f | 104.60 | 86.17 | 8,704 | 1,036 |
| Matrix4f | 152.48 | 129.61 | 24,650 | 5,962 |

To compare builds, run `python3 -B tests/benchmarks/coverage/android_matrix_rounding.py DIR`
with a new temporary directory name before changing the compiler. Rebuild and
repeat with `DIR OUTPUT.json`. The script alternates both images on one portable
worker build for one warmup and nine timed launches each, including startup and
printing. A separate instrumented worker counts calls. The first table and the
zero/64/256 profile above record the original build.

## Print attributes, document information and page ranges

The [seven print batches](../../../benchmarks/coverage/android-aosp-print_attributes.json)
exercise 158 API 37 members. Three batches read 95 standard media sizes and
check dimensions, IDs, orientation, rotation, hashes and complete string output.
The fourth checks custom sizes, resolution and margins, including square media,
negative margins, integer overflow and equality across different labels.

Three more callers observe 16 print settings members, 12 document members
and eight page range members. Reusing a `PrintAttributes.Builder` updates the
previously returned object. Each `PrintDocumentInfo.Builder.build()` returns
an independent copy with a zero page count normalized to unknown. Builder
results have zero data size before any print service writes the document.
The range caller compares explicit bounds with `ALL_PAGES` and includes the
largest valid page index.

`print_attributes.py` compiles the selected Android method bodies with
`Preconditions`, `TextUtils.isEmpty` and `TextUtils.equals`. It resolves the
five generated color and duplex mode constants from the SDK class file.
The existing inventory already counts the inlined integer constants.
Build Tools 37.0.0 `aapt2` reads the 95 internal string resource IDs from the
pinned `android.jar`. The host source omits annotations, the hidden media
registry and its write, parcel methods and package manager access. Localized
`MediaSize.getLabel` and the six parcel members remain untested. No print
service or hardware is used.

Each new caller also runs a 256-iteration loop and prints its checksum. The
loops change color and duplex modes, build documents with varying page counts
and content types, or construct and read page ranges. The medians below include
startup and output over nine timed launches after one warmup, with rotating
executor order and identical inputs.

| Caller | Android source on JVM | ZX | Portable | Native |
| --- | ---: | ---: | ---: | ---: |
| PrintSettings | 20.04 ms | 2.79 ms | 67.79 ms | 3.36 ms |
| PrintDocuments | 17.90 ms | 2.67 ms | 79.66 ms | 3.34 ms |
| PrintRanges | 17.73 ms | 2.36 ms | 60.41 ms | 2.52 ms |

Regenerate the compiler table with
`python3 -B tests/coverage/android/aosp/print_attributes.py --write-header`.
`test_print_attributes.py` also compares object identity and exception messages
against the source classes, including invalid modes, page counts and range
bounds. It checks rejection of hidden constructors and invalid arities.
Those extra tests add no coverage credit.

## Health Connect units, exercise data and record samples

The [three unit batches](../../../benchmarks/coverage/android-aosp-health_units.json)
compare all 66 public methods on the 11 API 37 scalar unit classes. Each class
contributes its factory, getter, ordering, equality, hash and string conversion.
The JVM runs the Android source classes with platform annotations removed.
The SDK jar supplies the caller signatures. No health records or services are
involved.

The cases include decimal fractions, signed zeros, infinities and NaN. Android
considers the two zeros equal but orders and hashes them differently. The
benchmarks time whole processes with one warmup and nine measured runs per
batch and executor. `test_health_units.py` also checks imports, object identity,
null comparisons and rejection of invalid calls without adding coverage credit.

The same suite compares 61 more SDK members across all 17 nested types in
`ExerciseCompletionGoal` and `ExercisePerformanceGoal`. The two callers check
constructor identity, getters, equality, hashes and four singletons. The JVM
uses both complete Android goal classes with annotations removed, the Android
units above and the JDK's `java.time.Duration`. The tests cover each bound of
two-value goals separately. Additional cases verify null rejection, exertion
limits, distinct goal types, signed zeros, NaN and invalid calls.

The [paired measurements](../../../benchmarks/coverage/android-goal-cost.json)
keep the callers and their output checks intact while varying only the loop
bound. The completion caller constructs a distance goal with variable rest,
reads its length and duration and hashes the pair. The performance caller
builds a heart-rate range, reads both limits and hashes it. Times include
portable process startup and output. The harness checks every run against the
JVM and rotates the launch order after each round. After the four-executor
capture, regenerate the paired data at a new path with
`python3 -B tests/benchmarks/coverage/android_goal_cost.py OUTPUT.json`.

The [initial profile](https://git.waozi.xyz/ziran/ziran/src/commit/730ef2c58430ac1902c7660ac03856e346fda500/tests/benchmarks/coverage/android-goal-cost.json)
used exponent and power calls to reconstruct the bits of every length being
hashed. The [direct-bit profile](https://git.waozi.xyz/ziran/ziran/src/commit/1a0e121f2c47793ad70d4a7a95a9bcf37b243f19/tests/benchmarks/coverage/android-goal-cost.json)
reads the two 32-bit words with a reusable `DataView` and
canonicalizes NaN. The same portable worker ran identical Java callers with
identical JVM output in both profiles. The separate instrumented worker is
excluded from the times. Each cell shows a nine-run median in milliseconds.

| Portable workload | 0 iterations | 256 iterations | 1,024 iterations |
| --- | ---: | ---: | ---: |
| Distance and rest, initial | 75.90 | 186.09 | 512.96 |
| Distance and rest, direct bits | 73.29 | 160.16 | 354.14 |
| Heart rate, initial | 68.73 | 66.88 | 83.26 |
| Heart rate, direct bits | 68.85 | 69.52 | 85.20 |

Distance and rest took 31% less time at 1,024 iterations. Heart rate uses
integer bounds and took 2.3% longer at that count. These are separate runs
on a shared host. The four-executor capture has its own timing samples and
showed higher launch times across all four executors in the second run.

### Laps, segments and route locations

Three callers cover 42 more SDK members across the value classes and their
builders. Only `Location.CREATOR` and
`Location.writeToParcel` remain untested across those six classes. The JVM
runs the pinned Android 37 method bodies, including `TimeInterval` and the
range validators, with JDK `Instant` and the Android units above. The source
extraction omits platform annotations, parcel transport and internal record
conversion. Focused tests also check builder reuse, cleared values, exception
messages and intervals whose endpoints differ by less than a millisecond.

The [first four-executor capture](https://git.waozi.xyz/ziran/ziran/src/commit/72eb62492b48b97dd05b7f82a3be85c7af5b3eff/tests/benchmarks/coverage/android-aosp-health_units.json)
recorded these whole-process medians in milliseconds at 256 iterations.

| Caller | SDK members | Android source on JVM | ZX | Portable ZX | Native |
| --- | ---: | ---: | ---: | ---: | ---: |
| ExerciseLaps | 8 | 19.56 | 5.33 | 124.82 | 6.36 |
| ExerciseSegments | 20 | 18.62 | 5.32 | 119.28 | 6.60 |
| ExerciseRouteLocations | 14 | 19.47 | 5.16 | 104.62 | 6.61 |

The [paired runs from that capture](https://git.waozi.xyz/ziran/ziran/src/commit/72eb62492b48b97dd05b7f82a3be85c7af5b3eff/tests/benchmarks/coverage/android-goal-cost.json)
vary lap length, segment index and repetitions,
and location altitude. Each loop builds a value and reads its fields. Both
interval builders also compare the endpoints. The extra time in milliseconds
is the median of nine within-round differences from the zero-iteration run.
A separate instrumented worker counts frames.

| Caller | 0 | 256 | 1,024 | Extra at 256 | Extra at 1,024 | Frames per iteration |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| ExerciseLaps | 76.39 | 123.25 | 228.80 | 46.79 | 149.83 | 28 |
| ExerciseSegments | 74.57 | 119.94 | 235.12 | 43.87 | 156.21 | 28 |
| ExerciseRouteLocations | 75.22 | 101.24 | 165.74 | 27.98 | 92.76 | 16 |

At 256 iterations the Java callers, compiler, portable worker and reference
outputs matched the four-executor capture. The two builds embed different
relative paths for `numeric.c` and `calendar.c`, so the paired results retain
both ZX image hashes. The extra times measure loop cost on this host.

### Timestamped samples and sleep stages

The [initial sample capture](../../../benchmarks/coverage/android-aosp-health_units.json)
covers 200 SDK members. The last 31 are all public members of six nested
classes. `RateSamples` builds a heart rate and a step cadence sample on each
iteration. `UnitSamples` creates power, speed and skin temperature delta
samples and reads the underlying quantities. `SleepStages` builds one stage
per iteration, cycling through all eight valid types.

The JVM runs the five complete nested sample classes from Android 37 with
nullability annotations removed. For sleep stages it uses the Android stage
constructor, accessors, equality, hash, type set and interval validation.
The enclosing records, internal stage conversion and device services are
outside this comparison. Cycling cadence depends on a platform flag absent
from the reference archive and is excluded.

The focused checks compare range errors and null handling, distinct readings,
unit identity and timestamps within one millisecond. Equal timestamps at
that precision can produce different hashes because Android hashes the
full `Instant`. A step cadence of NaN also compares unequal to itself.

Whole-process medians in milliseconds at 256 iterations include launch and
output. Each executor ran one warmup followed by nine measured rounds.

| Caller | SDK members | Android source on JVM | ZX | Portable ZX | Native |
| --- | ---: | ---: | ---: | ---: | ---: |
| RateSamples | 10 | 20.12 | 4.62 | 101.35 | 5.98 |
| UnitSamples | 15 | 20.84 | 6.37 | 127.80 | 7.10 |
| SleepStages | 6 | 18.14 | 4.11 | 107.37 | 5.51 |

The [portable comparison](../../../benchmarks/coverage/android-goal-cost.json)
varies only the loop bound. Each bound has its own JVM output check. At the
normal bound the two captures agree on compiler, worker, Java source and
reference output. As above, the receipt retains both image hashes. Extra
milliseconds are the median of paired differences from the zero-iteration
control. All nine rounds took longer than the control at each nonzero bound.

| Caller | 0 | 256 | 1,024 | Extra at 256 | Extra at 1,024 | Frames per iteration |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| RateSamples | 75.90 | 98.25 | 117.74 | 24.32 | 45.21 | 7 |
| UnitSamples | 74.16 | 117.84 | 207.39 | 43.70 | 133.77 | 22 |
| SleepStages | 75.21 | 103.10 | 173.06 | 27.00 | 96.11 | 17 |

The separate frame counts show three unit allocations and three sample
constructions per `UnitSamples` iteration. Each `SleepStages` iteration
checks endpoint order and converts both instants to epoch seconds.

### Portable Health Connect comparison

The [paired benchmark](../../../benchmarks/coverage/android-health-pair.json)
compares two Java frontend builds on the same portable worker. The original
18 images match the preceding cost capture byte for byte. The worker has
changed since that capture, so the table uses only the alternating runs.
Each pair used identical Java source and checked the same Android result.
There were two warmup pairs and twelve measured pairs per row, with the
first launch alternating between builds. Times include launch and output.

| Caller | 256 before → after (ms) | 1,024 before → after (ms) | Faster pairs at 1,024 | Frames per iteration before → after |
| --- | ---: | ---: | ---: | ---: |
| RateSamples | 107.08 → 105.82 | 121.98 → 122.68 | 7/12 | 7 → 5 |
| UnitSamples | 128.75 → 123.53 | 214.81 → 202.68 | 11/12 | 22 → 13 |
| SleepStages | 113.24 → 107.16 | 186.46 → 129.75 | 12/12 | 17 → 4 |
| ExerciseLaps | 129.14 → 106.07 | 235.20 → 179.15 | 12/12 | 28 → 14 |
| ExerciseSegments | 129.73 → 108.10 | 241.73 → 179.00 | 12/12 | 28 → 15 |
| ExerciseRouteLocations | 103.60 → 103.54 | 174.77 → 171.48 | 7/12 | 16 → 15 |

At 1,024 iterations the median launch time fell 30.4% for sleep stages,
23.8% for laps and 26.0% for segments. These constructors now check time
order using the normalized UTC fields of `Instant`. Sample constructors
call the null error helper only on failure, and unit getters read the stored
scalar directly. Rate samples and route locations showed no consistent timing
gain. Frame counts come from a separate worker with the zero-loop count
subtracted. The [optimized four-executor run](../../../benchmarks/coverage/android-health-optimized.json)
checks all 200 members against the same Android reference. The two harnesses
use different relative paths for C imports and retain separate image hashes.

### Smaller images for epoch timestamps

Java callers using `Instant.ofEpochMilli` or `Instant.ofEpochSecond` can now
omit the zone, chronology, parsing and temporal-field code. Both paths use the
same Gregorian conversions, timestamp arithmetic, comparison and hash code.
A fresh exercise builder that goes directly through SDK setters to `build()`
initializes the final value in place. A builder saved for reuse still creates a
separate snapshot on each call. Tests compare nested chains, setter failures,
argument order and object identity with the pinned Android implementation.

The [second paired run](../../../benchmarks/coverage/android-health-compact-pair.json)
uses a rebuilt baseline with the preceding Java implementation. Its compiler and
image hashes differ from the first capture. The Java inputs, reference output
and baseline frame counts agree. Both sides of the new comparison use one
portable worker and alternating launches as above. Sizes use the 256-iteration
images. Times are whole-process medians in milliseconds.

| Caller | Image bytes before → after | 0 iterations | 256 iterations | 1,024 iterations | Faster pairs at 1,024 |
| --- | ---: | ---: | ---: | ---: | ---: |
| RateSamples | 248,644 → 105,884 | 123.10 → 96.36 | 109.24 → 72.01 | 127.31 → 114.20 | 12/12 |
| UnitSamples | 255,016 → 112,168 | 80.51 → 77.19 | 125.11 → 94.90 | 201.39 → 181.31 | 11/12 |
| SleepStages | 204,688 → 61,152 | 89.20 → 77.89 | 116.71 → 82.16 | 134.62 → 98.05 | 12/12 |
| ExerciseLaps | 250,668 → 108,648 | 84.30 → 72.54 | 100.20 → 88.21 | 191.98 → 142.22 | 12/12 |
| ExerciseSegments | 253,928 → 112,512 | 102.36 → 88.99 | 127.40 → 105.40 | 200.03 → 171.88 | 10/12 |
| ExerciseRouteLocations | 252,224 → 111,032 | 86.90 → 79.59 | 109.75 → 95.26 | 180.48 → 149.49 | 12/12 |

At 256 iterations all 72 pairs finished sooner with the smaller images. At
1,024 iterations 69 of 72 pairs did. Compare builds within each column. Host
load varied between bounds, especially for the zero-iteration rate sample.
The zero-iteration probes still perform their fixed checks and print output.
After subtracting those checks, frames per iteration fell from 14 to 10 for
laps, 15 to 13 for segments and 15 to 10 for route locations. The rate,
unit and sleep probes saved 181 frames each at startup and kept their previous
per-iteration counts. The [four-executor check](../../../benchmarks/coverage/android-health-compact.json)
used the same final compiler and worker and matched all 200 SDK members.

To reproduce, use the current benchmark script for both builds. Run
`python3 -B tests/benchmarks/coverage/android_health_pair.py BEFORE` with
the baseline compiler. Choose a new directory on the same filesystem as
`$TMPDIR` and keep it through the second run. After rebuilding, repeat the
command with an additional `RESULT.json` argument. For the four-executor
check, pass `health_units` and a separate output file to `measure.ts` as
described above.

### Epoch arithmetic and numeric conversions

The next Java frontend stores UTC days, seconds of day and nanoseconds for
programs that only construct epoch instants. It converts to Gregorian fields
when printing dates. Health Connect uses just the comparison and hash helpers
unless the caller also needs boxed numbers. Direct integer casts of validated
readings skip saturation. Unrestricted units, altitudes and arithmetic results
keep it. Division and remainder still check variable and zero divisors.

The [third paired run](../../../benchmarks/coverage/android-health-scalar-pair.json)
uses the same Java inputs and Android reference outputs. The baseline includes
Java collection changes through `b8c083d`. The measured build includes the
Health Connect changes in `b5a0515` and Java exception changes through `4a9ab62`.
Image sizes use 256 iterations. Subtracting the zero-iteration frame count
isolates calls per iteration. Times include startup and output in milliseconds.

| Caller | Image bytes | Frames per iteration | 256 iterations | 1,024 iterations | Faster pairs at 1,024 |
| --- | ---: | ---: | ---: | ---: | ---: |
| RateSamples | 105,800 → 61,016 | 5 → 2 | 86.91 → 75.28 | 217.76 → 183.39 | 10/12 |
| UnitSamples | 112,084 → 67,644 | 13 → 6 | 217.59 → 173.60 | 233.21 → 185.34 | 12/12 |
| SleepStages | 61,112 → 45,904 | 4 → 2 | 72.37 → 71.21 | 106.16 → 109.19 | 6/12 |
| ExerciseLaps | 108,564 → 66,796 | 10 → 9 | 86.87 → 69.37 | 135.84 → 123.83 | 11/12 |
| ExerciseSegments | 112,428 → 70,544 | 13 → 10 | 102.00 → 93.93 | 150.26 → 131.67 | 12/12 |
| ExerciseRouteLocations | 110,948 → 67,096 | 10 → 8 | 107.41 → 99.71 | 139.93 → 133.68 | 9/12 |

At 256 iterations, 55 of 72 pairs finished sooner and all six process medians
fell. At 1,024 iterations, 60 of 72 finished sooner. SleepStages split 6–6
and its median rose 2.9%. The reduction in call counts held at both bounds.
Launch times varied with host load. Compare only within a matched pair of builds.

The [four-executor check](../../../benchmarks/coverage/android-health-scalar.json)
matched all 200 SDK members. A shared rebuild changed the compiler binary
between that check and timing. The portable worker, six Java callers at 256
iterations and their reference outputs matched across both runs. A third build
[reproduced all 18 timed images](../../../benchmarks/coverage/android-health-scalar-rebuild.json)
byte for byte with the same tracked Java sources. To verify a rebuild, run the
baseline command above with the final compiler in a fresh directory and
compare its `before.json` image hashes with `after.images` in the paired run.

## Integer graphics geometry

The [geometry batches](../../../benchmarks/coverage/android-aosp-graphics_geometry.json)
exercise 13 of 16 `Point` members, 41 of 44 `Rect` members and 15 of 17
`Insets` members. The eight untested members are the three `CREATOR` fields,
three `writeToParcel` methods and two `readFromParcel` methods. No Android
parcel or device service is involved.

`graphics_geometry.py` extracts the original API 37 method bodies, fields,
rectangle pattern matcher and `TextUtils.isEmpty` from the pinned archive.
It omits platform annotations, parcel transport and unrelated diagnostics.
The Android sources compile separately from the SDK callers so the ZX build
cannot resolve reference classes as application sources. Tests check copy and
alias behavior, half-open bounds, failed intersections, empty unions, integer
overflow, fractional centers, flattened coordinates and inset arithmetic.
`test_graphics_geometry.py` also checks invalid calls, parsing exceptions,
zero-inset identity and mutation through a listener without counting extra IDs.

Median elapsed milliseconds from launch to exit, with the same input and
output checks on all four executors, are shown below. Each cell summarizes
nine timed launches after one warmup. These numbers include process startup.

| Batch | Android source on JVM | ZX | Portable | Native |
| --- | ---: | ---: | ---: | ---: |
| Point | 37.65 | 3.02 | 61.68 | 2.90 |
| Rect | 26.95 | 3.37 | 83.29 | 4.89 |
| Insets | 31.65 | 2.68 | 62.65 | 2.98 |

## Floating-point graphics geometry and half precision

The [seven callers](../../../benchmarks/coverage/android-aosp-float_geometry.json)
check 157 members against API 37. They cover 17 `PointF`, 39 `RectF`, all 16
`ColorMatrix`, all 20 `android.opengl.Matrix`, 16 `Matrix44` members and all
49 public constructors and methods of `android.util.Half`.
The point and rectangle classes still lack `CREATOR`, `writeToParcel` and
`readFromParcel` coverage.

`float_geometry.py` uses the pinned Android classes and `FastMath.round`
with the integer geometry sources above. The SDK jar supplies the caller
signatures. Every counted member has a direct reference in `main` and a
printed observation. The loops add 256 point translations and distance
calculations, 256 rectangle transformations and clipping tests, or 256
rotations distributed across all three color axes. The OpenGL caller performs
256 rotations and matrix products with a checksum over changing rows.

The JVM executes the complete, unmodified `ColorMatrix.java` from the archive.
The caller prints the binary32 bits of all 20 coefficients after changes,
including RGB/YUV conversion, saturation, and multiplication in both orders.
It checks that copies stay independent, `getArray()` remains live and invalid
rotations reset the matrix before throwing. A separate test multiplies a
matrix by itself in place and compares every result with Android.

The OpenGL caller executes the complete Java `Matrix` implementation from
Android 37 revision 2, omitting only the AndroidX `NonNull` annotation and
import. This is array arithmetic on the host JVM and needs no GPU or GL context.
The Java adapter uses ZX's existing float rounding and math operations. Android
requires offset ranges, partially overlapping inputs, two different Euler
formulas and a specific order of rounded sums in `invertM`. The shared by-value
4×4 inverse uses a different determinant expansion. The caller prints all float
bits including the elements outside the requested range. Extra tests cover
singular and near-singular matrices, signed zero products, invalid ranges and
12 further inputs for inversion and overlapping multiplication.

`Matrix44` stores its values in row-major order. Its caller checks both map
overloads, the exact array lengths, copies, transform chaining, inversion,
identity, equality and hashing. Its loop translates, concatenates and maps
256 inputs. The pinned source omits the constructor that calls the native
3×3 `android.graphics.Matrix` and strips framework annotations. That constructor
and locale-dependent `toString()` remain untested. Separate checks compare
self-concatenation and inversion on 12 matrices, singular and nearly singular
inverses, signed zero, NaN, a rotation axis whose components sum to zero,
nulls and invalid dimensions. The Java adapter retains Android's order of
rounded 2×2 minors and its axis normalization by component sum.

Run `python3 -B -m unittest discover -s tests/coverage/android/aosp -p test_float_geometry.py`
for both profiles, invalid calls and additional Android comparisons covering
signed zero, NaN, infinities, nulls and conversion at the binary32 precision
boundary. These additional checks do not add IDs.

Median launch-to-exit times in milliseconds include startup and printing.
All outputs matched during one warmup and nine measured rounds in rotating order.

| Caller | Android source on JVM | ZX | Portable | Native |
| --- | ---: | ---: | ---: | ---: |
| PointF | 27.69 | 3.39 | 75.61 | 3.73 |
| RectF | 27.77 | 3.65 | 100.77 | 3.91 |
| ColorMatrix | 21.75 | 3.81 | 111.36 | 4.48 |
| OpenGL Matrix | 21.74 | 5.44 | 173.62 | 4.54 |
| Matrix44 | 21.27 | 6.31 | 195.38 | 4.42 |
| HalfValues | 18.46 | 3.83 | 92.11 | 4.37 |
| HalfBits | 22.20 | 3.39 | 89.93 | 4.09 |

### Half precision

`HalfValues` checks 19 constructors, factories and instance methods. `HalfBits`
checks the other 30 methods, including signed zero, subnormals, infinities,
signaling NaNs, ties to even, overflow and hexadecimal output. The 13 SDK
constants already have separate coverage. The reference compiles both
`android.util.Half` and `libcore.util.FP16` from Android 37 revision 2 with
only platform annotations and their imports removed. The SDK jar is absent
from the JVM runtime classpath.

An additional comparison visits all 65,536 encodings on both Java profiles.
It checks non-NaN float round trips and compares checksums for binary32
bits, rounding, bit extraction and ordering with a second varying operand.
It also exercises hexadecimal input, malformed numbers and nulls. The Java
frontend uses its existing exact-integer range for `longValue()`, so converting
infinities to the extrema of a Java long remains outside this comparison.

The [paired portable runs](../../../benchmarks/coverage/android-half-cost.json)
keep the output statements and vary only the exercise loop bound. The first
caller boxes changing floats and reads their bits, integer values and hashes.
The second converts, rounds and compares changing pairs. Each variant has
its own Android-source JVM output check. The 256-iteration caller bytes and
reference output match the four-executor run. Each capture records its own
compiler and image hashes because the frozen SDK and working tree resolve
`numeric.c` at different entry-relative paths. Timings include startup and
printing, with one warmup and nine rotated samples. Frame counts come from
separate instrumented runs.

| Caller | 0 iterations (ms) | 256 (ms) | 1,024 (ms) | Frames at 0 / 256 / 1,024 |
| --- | ---: | ---: | ---: | ---: |
| HalfValues | 65.88 | 83.96 | 118.79 | 240 / 4,592 / 17,648 |
| HalfBits | 65.87 | 77.26 | 120.15 | 251 / 5,627 / 21,693 |

Run `python3 -B tests/benchmarks/coverage/android_half_cost.py OUTPUT.json`
with a new output path to repeat the paired comparison.

### Matrix multiplication cost

The [paired comparison](../../../benchmarks/coverage/android-graphics-product.json)
uses the same OpenGL and `Matrix44` callers as the four-executor measurement.
Both use the Java adapter's existing column-major product. Reversing the
operands computes the row-major product for `Matrix44`. The optimized loop
reads each right-hand column once for all four output rows, retaining separate
binary32 rounding for each multiplication and addition. This reduces reads
from the right-hand array from 64 to 16 per 4×4 product.

| Caller | ZX before (ms) | ZX after (ms) | Portable before (ms) | Portable after (ms) |
| --- | ---: | ---: | ---: | ---: |
| OpenGL Matrix | 4.66 | 4.21 | 207.82 | 172.61 |
| Matrix44 | 4.66 | 4.36 | 225.64 | 193.89 |

Run `python3 -B tests/benchmarks/coverage/android_graphics_product.py DIR`
with a new temporary directory name before changing the product loop in
`android_gl_matrix.h`. The baseline used the inner `j` loop from compiler
revision `698f686` with both callers enabled. Rebuild and repeat with
`DIR OUTPUT.json`. The script checks the caller and Android output hashes,
alternates the two images on each executor and verifies every launch. Times
include startup and output, with one warmup and nine measured pairs per target.

### Portable workload cost before sparse array optimization

Run `python3 -B tests/benchmarks/coverage/android_portable_cost.py` with a new
output path. The [original profile](../../../benchmarks/coverage/android-portable-cost.json)
predates the addition of the color matrix caller.
The script verifies the normal Java caller hashes against both four-executor
captures. It varies only the exercise loop bound, recompiles each variant and
checks each launch against that variant's Android source output. Zero iterations
retain startup, individual observations and printing. The table gives median
milliseconds over nine launches per variant after one warmup, rotating order.

| Caller | Zero iterations | Normal | Four times normal |
| --- | ---: | ---: | ---: |
| PointF | 69.13 | 70.17 | 118.61 |
| RectF | 68.48 | 103.86 | 195.58 |
| SparseArray | 65.70 | 212.88 | 552.65 |
| LongSparseArray | 64.51 | 216.09 | 560.17 |

At 256 iterations the point median is within the spread of the zero-iteration
samples. The rectangle median rises by 35 ms. The two sparse array callers
add 147 and 152 ms for 16 rounds. Separate instrumented launches show 4,096
extra `java_f32` entries for points and 9,712 for rectangles. Each sparse
array workload enters `compact` about 3,000 times, including checks that
return immediately. Entry counts do not measure time inside those functions.

### Sparse array insertion and compaction

The [before](../../../benchmarks/coverage/android-sparse-before.json) and
[after](../../../benchmarks/coverage/android-sparse-after.json) captures use
the same portable worker, caller hashes and Android outputs. The compiler
now moves parallel array suffixes with `splice` and checks for pending
deletions before entering compaction. The upper bound check still runs
before compaction. Tests cover insertions into previously compacted arrays,
null values, pending removals and a negative index on a dirty array.

| Portable caller | 16 rounds before | 16 rounds after | 64 rounds before | 64 rounds after |
| --- | ---: | ---: | ---: | ---: |
| SparseArray | 226.60 ms | 175.23 ms | 563.65 ms | 473.18 ms |
| LongSparseArray | 216.52 ms | 160.92 ms | 566.47 ms | 472.14 ms |

The 16-round `SparseArray` launch entered `compact` 19 times, down from
3,071. `LongSparseArray` went from 3,050 entries to 18. The two changes
were measured together. The figures include startup and output.

## Email address tokens

The [address caller](../../../benchmarks/coverage/android-aosp-rfc822.json)
observes all 13 `Rfc822Token` members and all 6 `Rfc822Tokenizer` members.
It checks nullable fields, aliasing, equality and hashing, quoting and escaping,
name and address splitting, cursor positions and appending to a populated list.
`rfc822.py` compiles both classes from the pinned API 37 sources, removing
only platform annotations and the widget interface dependency. The caller
compiles separately against the SDK. The JVM loads the source classes without
the stub jar. Each executor runs the same caller and must match all 19 lines.

Run `python3 -B -m unittest discover -s tests/coverage/android/aosp -p test_rfc822.py`
to compare both Android profiles and check malformed input, every cursor
position in the edge cases, null arguments, widget interface dispatch and
invalid calls. These checks add no member IDs.

After one warmup, nine timed launches per executor in rotating order gave
median launch-to-exit times of 27.30 ms on the JVM, 3.32 ms on ZX, 74.79 ms
on portable and 3.76 ms on native. These figures include startup.

## Prescribed text segments

The [boundary caller](../../../benchmarks/coverage/android-aosp-segments.json)
checks the `PrescribedSegmentFinder` constructor and all four boundary searches.
The first observation reads a boundary before and after editing the original
array. Each search then visits 13 offsets around adjacent and separated ranges.
`segments.py` compiles the pinned API 37 `SegmentFinder` source and the two
`Preconditions` methods used for validation. The SDK jar supplies the caller's
compile-time API. The JVM runs the separately compiled Android sources.

Run `python3 -B -m unittest discover -s tests/coverage/android/aosp -p test_segments.py`
to compare both Android profiles and check empty ranges, integer limits,
invalid arguments, exception messages, import resolution and superclass calls.
Only the five concrete members receive new coverage. The abstract base constructor
is not directly invoked by the measured caller. Grapheme and word segmentation
use different implementations and remain outside this measurement.

The median time from launch to exit was 20.11 ms for the Android source on
the JVM, 2.58 ms for ZX, 66.29 ms for portable and 2.74 ms for native. The
harness checked identical output on every launch and rotated executor order
for nine timed rounds after one warmup. These times include process startup.

## Plain text cursor movement

The [cursor caller](../../../benchmarks/coverage/android-aosp-text_boundaries.json)
constructs a `SegmentFinder` subclass and walks mixed text in both directions
128 times. It also calls `TextUtils.getOffsetBefore` and `getOffsetAfter` on a
string and a mutable builder. The bytecode check follows allocation in `main`
through the empty subclass constructor to the SDK superclass constructor.
Only those three SDK members count. The caller supplies the abstract methods.

`text_boundaries.py` compiles the pinned Android 37 base class, `Spanned` and
both original offset methods. The SDK jar resolves `ReplacementSpan` at compile
time and stays off the JVM runtime classpath. The measurements cover plain text.
Replacement spans, ICU word boundaries and paint-dependent grapheme boundaries
remain unverified. Starting at zero, Android advances to UTF-16 offset 1 in
`é` (before the combining accent) and 2 in `👩‍💻` (before the joiner).
Treating either sequence as one grapheme would skip a valid offset.

Run `python3 -B -m unittest discover -s tests/coverage/android/aosp -p test_text_boundaries.py`
for both compiler profiles, including unpaired surrogates, null and invalid
indices, custom `CharSequence` access order and rejected constructor calls.

Median launch-to-exit times over nine rotating rounds after one warmup were
28.06 ms for Android source on the JVM, 3.62 ms for ZX, 125.72 ms for portable
and 3.44 ms for native. Every launch produced the same output. The original
portable median for this caller was 194.46 ms.

Run `python3 -B tests/benchmarks/coverage/android_text_offsets.py` to profile
portable launches separately. The [before](../../../benchmarks/coverage/android-text-offsets-before.json)
and [after](../../../benchmarks/coverage/android-text-offsets.json) runs use the
same worker and compare every launch with pinned Android source. A separate
instrumented launch counts function entries. With 128 walks, one code-point
lookup per string step reduced `$charUnit` calls from 6,278 to 3 and total
frame entries from 22,314 to 9,252. Mutable sequences retain their `charAt`
access order. All 309 edge observations matched.

| Portable launch | Before | After |
| --- | ---: | ---: |
| No walk | 61.58 ms | 60.80 ms |
| 128 walks | 183.82 ms | 137.93 ms |
| 1,024 walks | 666.34 ms | 527.55 ms |
| Edge cases | 78.73 ms | 72.93 ms |

## Simple string splitter

The [splitter caller](../../../benchmarks/coverage/android-aosp-splitter.json)
checks all six public members declared by `TextUtils.SimpleStringSplitter`
against the nested interface and implementation from Android 37. The iterator
shares its cursor with the splitter. Resetting the string also resets existing
iterator references. The caller checks leading and interior empty fields, a
trailing delimiter, a mid-string reset and a non-ASCII delimiter. The bytecode
check follows the call to `remove()` and verifies that the printed boolean
reports whether it threw `UnsupportedOperationException`.

Run `python3 -B -m unittest discover -s tests/coverage/android/aosp -p test_splitter.py`
to check both Android profiles, enhanced loops, exhaustion, null resets,
imports, invalid calls and rejection of altered exception checks.

For 128 scans per launch, median times including startup were 18.48 ms for
Android source on the JVM, 2.51 ms for ZX, 61.56 ms for portable and 2.99 ms
for native. All four produced identical output during warmup and nine timed
rounds with rotating executor order.

## Spanned strings, selection and style metadata

The [span caller](SpanSelection.java) covers the 16 public `SpannableString`
members and 14 `SpannedString` members in the pinned SDK, 11 `Selection`
members and two `TextUtils` conversions. It checks UTF-16 boundaries, point
queries, priority order, clipped copies, snapshot independence, reversed
selections and paragraph navigation. Layout-dependent movement is excluded.

The reference runs Android 37 source on the host JVM. The SDK jar supplies
compile-time signatures only. The reference keeps the shared span store and
uses the selection and text methods that need no layout. It removes platform
annotations and replaces two ART array allocation calls with Java reflection.
The harness verifies the compiled superclass, SDK caller bytecode, runtime
class origins and output. The [capture](../../../benchmarks/coverage/android-aosp-spans.json)
records all five caller hashes and the reference classes.

Two [style callers](spans.py) cover 23 constructors and 67 methods across
16 classes. They check size and font weight defaults, colors, paragraph
margins, URLs, annotations, suggestion updates through an alias, span type
IDs, content descriptors and string representations. The reference compiles
fields, constructors and methods from the pinned SDK sources with the
corresponding `TextUtils` and `Configuration` constants. The source slices
omit framework parents, painting, drawing, parcel I/O and click handling.
Those operations receive no credit.

`SpeechArguments` and `SpeechNumbers` add 109 SDK members across `TtsSpan`,
its 16 nested builders, `BaseBundle` and `PersistableBundle`. The exact member
lists are the two callers' `ids` arrays in the capture. The reference runs the
pinned Android builder bodies and in-memory bundle accessors. It uses the JDK
`HashMap` for `ArrayMap` storage and omits unparcelling and type-warning logging.
The checks cover typed reads, default values, numeric strings with leading zeros,
long arguments above 32 bits, omitted date fields, grammatical attributes and
shared updates after `build()`. Long inputs stay within the frontend's exact
integer range. The two `DecimalBuilder` overloads taking a double, parcel I/O,
other bundle types and speech synthesis remain outside the comparison.

Run `python3 -B -m unittest discover -s tests/coverage/android/aosp -p test_spans.py`
for both Android profiles. Additional cases cover invalid ranges, partial
selection updates, watcher callbacks, empty text, identity and class filters
across snapshots, margin overflow, interface aliases, null and mistyped bundle
values and invalid calls. They add no SDK IDs.

The selection caller repeats 64 updates, moves and range queries. Each style
and speech caller performs 256 iterations and prints a checksum alongside the final ID.
All four executors agreed during warmup and nine timed rounds with rotating
order. Median launch-to-exit times in milliseconds include startup and stdout.

| Caller | Android source on JVM | ZX | Portable | Native |
| --- | ---: | ---: | ---: | ---: |
| SpanSelection | 33.36 | 4.73 | 112.42 | 5.49 |
| CharacterSpans | 32.77 | 3.38 | 69.06 | 3.77 |
| ParagraphSpans | 38.73 | 3.00 | 76.21 | 3.01 |
| SpeechArguments | 21.49 | 4.36 | 94.95 | 3.62 |
| SpeechNumbers | 28.35 | 4.03 | 89.11 | 3.77 |

Run `python3 -B tests/benchmarks/coverage/android_span_cost.py "$TMPDIR/span-cost.json"`
with a fresh output path after the capture. The [portable comparison](../../../benchmarks/coverage/android-span-cost.json)
recompiles the callers with the same compiler and worker, changing only the
loop bound. The 256-iteration caller hashes and output match the main capture.
Each variant has its own Android reference. Frame counts are collected outside
the timed runs.

| Caller | 0 iterations | 256 iterations | 1,024 iterations | Extra frames per iteration |
| --- | ---: | ---: | ---: | ---: |
| CharacterSpans | 51.87 ms | 66.55 ms | 105.33 ms | 5 |
| ParagraphSpans | 40.68 ms | 73.39 ms | 112.31 ms | 9 |
| SpeechArguments | 58.88 ms | 89.83 ms | 175.47 ms | 20 |
| SpeechNumbers | 67.98 ms | 87.16 ms | 167.91 ms | 15 |

The character and paragraph loops each create two spans and read three values.
The speech loops build a time span and update its seconds through the builder,
or build a measurement and read back its numeric string. Both also read the
argument count. The time loop adds 20 frames per iteration and the measurement
loop adds 15, with the same frame counts per iteration at both nonzero bounds.

All three earlier callers retained identical ZX images and output. Compared
with the preceding capture, portable selection and character medians rose 21.0%
and 9.8%, while the paragraph median fell 4.7%. The runner and portable worker
hashes changed between captures. These shared-host measurements do not isolate
the cause of the timing changes.

### Paired portable span measurements

The Java frontend indexes spans by tag, skips callback queries when there are
no watchers and searches the underlying string for paragraph boundaries.
Speech builders store strings and ints directly and box longs to distinguish
numeric getter types. The Android reference checks also exercise changes of
type under one key, copied and removed watchers, adjacent newlines and UTF-16
boundaries. The [four-executor check](../../../benchmarks/coverage/android-span-optimized.json)
reproduced the original 242 SDK IDs and outputs. The two unaffected style
images remained byte-identical.

To reproduce the [paired measurements](../../../benchmarks/coverage/android-span-pair.json),
run `make -j1 build/ziran-compile` and the first command below before the Java
changes in compiler commit `a182e63`. Rebuild with those changes and run the
second command with the same temporary directory and a fresh output path.

```sh
python3 -B tests/benchmarks/coverage/android_span_pair.py "$TMPDIR/span-before"
python3 -B tests/benchmarks/coverage/android_span_pair.py "$TMPDIR/span-before" "$TMPDIR/span-pair.json"
```

Each variant ran against Android 37 source on the JVM. The standard callers
and before images match the original capture. The after images match the
four-executor check even though that check rebuilt the compiler with a different
binary hash. Each pair used the same Java source, expected output and frozen
portable worker. After two warmup pairs, twelve pairs alternated launch order.
Times are launch-to-exit medians in milliseconds including stdout. Paired savings
are the median of the twelve individual differences. Frames were counted separately.

| Caller | Iterations | Before | After | Paired savings | Faster pairs | Frames before → after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| SpanSelection | 0 | 70.36 | 72.59 | −2.53 | 2/12 | 638 → 441 |
| SpanSelection | 64 | 94.64 | 71.45 | 21.95 | 12/12 | 4,601 → 2,298 |
| SpanSelection | 512 | 282.20 | 166.48 | 115.32 | 12/12 | 32,377 → 15,290 |
| SpeechArguments | 0 | 59.94 | 59.96 | 0.35 | 6/12 | 516 → 356 |
| SpeechArguments | 256 | 95.01 | 75.91 | 16.03 | 11/12 | 5,636 → 3,684 |
| SpeechArguments | 2,048 | 295.74 | 222.93 | 70.72 | 12/12 | 41,476 → 26,980 |
| SpeechNumbers | 0 | 60.86 | 60.00 | 0.05 | 7/12 | 407 → 284 |
| SpeechNumbers | 256 | 81.19 | 78.00 | 3.46 | 9/12 | 4,247 → 2,588 |
| SpeechNumbers | 2,048 | 250.32 | 185.35 | 64.09 | 12/12 | 31,127 → 18,716 |

Zero iterations still run the setup and functional checks. Selection took
3.2% longer at that bound. The index adds storage per spanned string. At the
standard bounds the medians fell 24.5%, 20.1% and 3.9% respectively. At eight
times the work all 36 pairs improved. These timings cover the combined Java
changes on one shared host and cannot apportion savings to individual edits.
