# Java evidence

`npm run coverage:java` uses JDK 21 as the oracle and executes each ZX image in the C interpreter, portable
JavaScript interpreter and emitted native executable. Compilation is recorded
separately from execution. A successful lowering alone cannot pass a case.

`ZIRAN_COVERAGE_JOBS` sets the number of concurrent comparisons (default 1,
up to the number of available processors). Each worker uses a separate output
directory with the same frozen compiler and runtimes. The reference digest
uses program order and the report uses the reviewed fixture order.

Passing cases establish only their observed behavior. They do not prove that
the frontend or linked engine is language neutral. Java still uses shared
object, exception, string, bitwise and dynamic-operation compatibility paths.
Those dependencies remain debt even when all three executors match the JDK.

Numeric conversions and binary32 rounding are owned by
`src/compiler/frontends/java/numeric.c`, imported as portable C99 bodies by the Java
frontend. Typed float conversion, checked float-to-integer conversion after
Java saturation, and unsigned low-word multiplication share ZX typed operations.
No JavaScript Math namespace is required for these generated calls. This does
not claim complete Java numeric support (notably 64-bit Java `long`).

The numeric fixtures include a user class named Math, NaN and infinities,
integer saturation and truncation, two-stage byte/short/char narrowing,
single evaluation, binary32 ties/subnormals/overflow/signed zero, and low-word
integer products. Reference and backend failures must remain in live results.

Run the focused set (including existing float conversion regressions) with
`node tests/coverage/java/numeric.ts /absolute/scratch/directory`.

Run the saved-client binary-evolution fixtures with
`node tests/coverage/java/binary.ts /absolute/scratch/directory`. This compares
clients compiled against the original library with the current library on all
three executors, and checks that a missing explicit binding remains an error.
The runner retains both results and frozen-artifact measurement evidence.
Callable descriptors preserve attached member shapes, including Java static
methods, across saved-image imports. These fixtures establish the tested binary
evolutions; they do not establish complete Java binary compatibility.

The shared descriptor-merger regression is
`python3 tests/compiler/descriptor_merge.py`. A separate frontend regression,
`python3 tests/compiler/callable_properties.py`, checks callable properties
through TypeScript image re-exports without generated declaration files,
including typed rejection of invalid calls and property writes.

For a run that must use already compiled tools, prepare a new durable directory:

```sh
python3 tests/coverage/java/reproduce.py /absolute/new/preparation
python3 tests/coverage/java/test_reproduce.py
```

The preparation checks the SHA-256 digest of the ordered, distinct fixture IDs, current Make recipes,
cached compilation dependencies and archive hashes, executable hashes, and the
resolved JDK installation (including its modules). Every nested Make invocation
uses query mode: a stale target fails instead of rebuilding the SDK. An archive
manifest alone does not prove which final executable was linked. Retain the
actually observed build command and its following frozen measurement. Pass their
command ID and measurement path as `--observed-build ID --build-measurement FILE`.
The checker compares executable hashes and all captured production sources with
that retained evidence, alongside the current dependency/configuration checks.
Archives removed by cache retention are recorded as absent; executable identity
must still match the observed build evidence. A present archive with changed
bytes fails the preparation.

After the C worker releases the measurement lane, run with a fresh directory and
`--full` and the same build-evidence arguments. The checker retains source,
JDK, artifact and per-case results before and after execution and rejects drift.
`--case floating-to-int-boundaries` instead verifies one named regression and the
tooling; its evidence explicitly receives no full-suite or current-coverage credit.
Neither mode edits an existing report or publishes results.

## JDK calls

`methods.ts` and the module fixtures in `cases.ts` supply 76 independent Java programs for methods and constructors.
Each program exercises one named inventory entry, with a fresh JVM and the
same three ZX executors as the language cases. The tests cover selected string,
class, module, service discovery, enum, reference, reflection, threading and stream behaviors. Methods used only for
setup or observation receive no credit. These programs and the JLS programs
compile with `javac --release 21`.

## JDK field evidence

`python3 tests/coverage/java/constants.py` reads the pinned JDK's jmods with
our existing class-file reader. It regenerates the Java frontend lookup table
and a name/type manifest without expected values. The frontend inlines public
static final ConstantValue fields of type int, byte, short, char, boolean, float, double or
String. No runtime library or JDK process is needed by these ZX programs.

`node tests/coverage/java/constants.ts /absolute/scratch/directory` compares
3,062 field reads. JDK batches use javac source and target 21 with ALL-SYSTEM
because the inventory includes modules outside `--release 21`. Each field has
one line of output (characters widened to int, floating values compared numerically) and an independent comparison
on each executor. The checks give no credit to the declaring type or methods.

## JDK enum and class evidence

`python3 tests/coverage/java/enums.py` reads declaration order from the pinned
JDK. The enum cases observe names and ordinals of 1,200 fields, plus array size,
last member and lookup identity for 141 pairs of `values()` and `valueOf(String)`.
The Java 21 preview-only `ANY_PATTERN` retains its ordinal in the table.

`python3 tests/coverage/java/jdk_types.py` regenerates public class metadata
without initializing the classes. The 4,526 type cases compare the binary name
and modifiers of each class literal. They give no credit to constructors,
methods or fields of that class. Each batched expression gets a separate
result against the live JDK on all three executors.

## JDK objects and arrays

`python3 tests/coverage/java/descriptors.py` reads immutable singleton state and
alias identity from JDK 21. The separate test manifest contains only field
names and families. Field probes observe objects through their public APIs.
Method probes receive separate IDs and execute their own calls.

`arrays.ts` compares whole arrays and subranges, including copy padding, search
insertion points, and mutation boundaries. Batched setups run in separate Java
blocks. Sorting checks the resulting order and makes no concurrency claim.

`buffers.ts` exercises heap-backed byte, char, short, int, float and double
buffers. The probes inspect cursor and backing-array changes separately.
`sequences.ts` exercises explicit String collections, including duplicate
values and removal by index or value. Queue checks cover single-threaded
operations only. They do not establish blocking or synchronization behavior.

`maps.ts` checks String maps and sets against JDK 21. Range cases exercise
inclusive and exclusive endpoints, rejected writes and mutations from both
sides of a live view. Descending views clear a nested range. Comparator cases
use distinct keys that compare equal. The concurrent collection checks cover
single-threaded behavior, including mapped key additions and removals.
`callbacks.ts` uses a parallelism threshold above the map size to compare bulk
visits, searches, transformations and reductions on `ConcurrentHashMap`. The
frontend rejects requests for parallel bulk execution on multi-entry maps.

`vectors.ts` exercises
fixed 64-, 128-, 256- and 512-bit species, then compares eight lanes across
byte, short, int, float and double operations. Masked transfers check inactive
slots too. The probes use small, exactly representable values. They do not
establish full Java long support, machine-specific vector widths or SIMD speed.
