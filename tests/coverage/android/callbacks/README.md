# Android interface dispatch

The generated contracts also support application subclasses of 22 public
abstract Android framework classes. `aosp/framework_dispatch.py` checks their
418 declared overrides through the framework base types against the pinned
sources. Only measured application dispatch counts toward coverage. These
checks do not invoke Android system services.

The original callback suites use explicit imports of 535 public Android interfaces
with 1,194 abstract methods. Selecting `ZIRAN_JAVA_ENUM_SDK=android-37.0` enables
90 more interfaces with 695 abstract methods in `javax.*` and `org.*`, including
DOM, transform, SAX and row set contracts. The same profile enables 169
`java.*` interfaces with 701 abstract methods. Java callback probes compile
against the pinned SDK and patch its classes into their JVM modules. The
loader verifies each interface against the jar before dispatch. Before saving
results, both callback runners disassemble the compiled `main` methods and
check the owner, method name, descriptor and order of each credited call.
Calls in unused helpers cannot satisfy this check. The generator selects declared
abstract methods in the pinned SDK. A derived listener must implement all
inherited abstract methods. Each probe calls those methods and checks their
results as part of the derived contract. Only methods declared by the listener
receive IDs. For `EntityIterator`, the receiver implements `next()` with an
`Entity` result. Only `close()` and `reset()` earn IDs. Overloaded methods with distinct fixed argument counts use separate dispatch
slots. Variable-argument methods receive explicit arrays. For covariant
returns, the receiver implements the narrower method and the bridge emitted by
`javac` supplies the inherited descriptor. Bridge methods receive no IDs.
When overloads share an argument count, the static parameter types select the method.
Typed nulls distinguish the two routing callbacks. `MenuItem` tests integer
and object setters, and SAX readers test string and input source arguments.
The generic spliterator probe passes both a null and a live `Consumer`.
Annotations and contracts with unsupported signatures remain excluded. The Android profile resolves explicit imports of
`java.*`, `javax.*` and `org.*` parameter and return types used by these
contracts. A listener can be a parameter or result of another listener. The probes never
invoke or credit default or static methods.

The probes call listeners that take `Runnable`, `Callable`, `Consumer` or
`IntFunction` twice, first with null and then with an app implementation.
The receiver invokes each live action once and checks the values returned
by `Callable.call` and `IntFunction.apply`. The inspector probes also verify
that the action receives the signed integer argument. The caller checks the
return value, receiver state and action counter on both calls. Only the
declared listener method receives an ID.
Other Java library references use typed nulls. These checks cover dispatch and
type identity, without claiming behavior of the referenced library classes.

The enum probes pass `TimeUnit.MICROSECONDS` and arrays of
`LinkOption.NOFOLLOW_LINKS`. Receivers return named `Alignment`,
`FileVisitResult` and `RowIdLifetime` members. Both sides check enum identity.
The pinned JVM verifies the invocation descriptors in `main`. Reference-only
results from `dispatch_reference.py` earn no coverage credit.

`Object` and `CharSequence` arguments and results use nonempty strings.
Referenced listener types retain their methods even when two interfaces refer
to each other, as `Node` and `Document` do. Other framework references are
opaque nullable types with distinct identities.
Probes use null for those arguments and results and check both elements of array arguments and results.
Long arguments and results use positive and negative values outside the 32-bit
range. They remain within the exact integer range of the shared numeric type.
The Bluetooth scope includes LE scan and profile service listener dispatch.
The frontend maps numeric parameters to the shared numeric type. These tests
cover dispatch by argument count and exact parameter types. Overloads selected by numeric
conversion and exact numeric type rejection remain untested.

From the SDK root, run `python3 tests/coverage/android/callbacks/generate.py`
to check the shared JVM index or add `--write` to regenerate it. Build
`build/ziran-compile` and `build/ziran-run` before testing.

- `python3 tests/coverage/android/callbacks/test_contracts.py` checks batch integrity
  and verifies that both compilers reject a listener with the wrong parameter or return type.
- `node tests/coverage/android/callbacks/run.ts --check` compares the ZX
  interpreter with the reference JVM. It writes no coverage report.
  Append `--shared` for the separate `javax.*` and `org.*` batches.
- `node tests/coverage/android/behavior.ts --java-callbacks --report "$TMPDIR/java.json"`
  checks the Java interfaces separately from the lambda probes.
- `node tests/coverage/android/behavior.ts --shared-callbacks --report "$TMPDIR/shared.json"`
  checks all three executors and retains every SDK inventory entry.
- `node tests/coverage/android/callbacks/run.ts "$TMPDIR/android-callbacks.json"`
  additionally checks portable and native execution with frozen artifacts.

The same Java class implements the imported interfaces and calls each method
through its interface type. Each call must update the receiving instance with
its own method index, validate the supplied arguments and return the expected
value where applicable. The JVM loader requires every Android interface to
come from the pinned jar. No Android stub body is invoked. This measures app
implementations of callback contracts. It does not test OS event delivery,
alarm scheduling, or hardware. This focused report is separate from the SDK
aggregate. Never add it to another run without checking individual API IDs and
artifact provenance.

## Additional JVM reference checks

Run `python3 -B tests/coverage/android/callbacks/dispatch_reference.py` from the
SDK root with JDK 21. It exercises 1,331 additional abstract methods across
81 interfaces. The generated callers use qualified types and typed arguments
for overloads with the same argument count. `javap` verifies the sequence of
`invokeinterface` owners, names and descriptors in each caller. The JVM checks
argument values, receiver state, return values and live action calls. An
isolated `java.base` patch loads `Iterable` from the pinned jar.

Add `--check-zx` to compare each caller with the ZX interpreter. This also
runs the [pinned Android source checks](../aosp/README.md) for 107 methods on
eight interfaces needed during JVM startup and 125 methods on 15 abstract XML
classes. The source checks load Android’s implementations in `java.base` and
`java.xml` and verify the origins and descriptors of the calls. Each XML
fixture implements the abstract methods and invokes them through its base
class. No documents are parsed.

The check requires 1,563 distinct method IDs across the three groups. It
writes no coverage report. For the timed comparison run the `dispatch`,
`boot_dispatch` and `xml_dispatch` [measurement commands](../aosp/README.md#timed-comparisons).
The first uses the SDK jar and both class loaders. The others use the Android
source patches in separate JVMs. Each comparison checks all three Ziran
executors and records the source and binary hashes for every batch.
