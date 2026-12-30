# Android

`npm run coverage:android -- --report /tmp/android-coverage.json` measures
Android constant access, class identity, enum behavior and callback dispatch against the full pinned
public API inventory.
`npm run coverage:android` runs the same comparisons without saving a report.
`python3 tests/coverage/android/run.py --inventory-only` checks inventory
integrity without exercising APIs or adding passing credit.

After recording new source comparisons, run `python3 website/scripts/site_reports.py platform android`
to verify the saved SDK probes and source captures, then refresh just the Android
report, downloads and coverage card. This does not run the probes again.

- Pinned artifact: Android 17 (API 37.0), platform directory `android-37.0`,
  platform revision 2, android.jar sha256
  `bf1b4387cc7ca94fc6ef684f040d9d16fbf16248e181819f020736ea2053f177`
  (43,044,472 bytes).  The runner resolves `$ANDROID_SDK_ROOT`,
  `$ANDROID_HOME`, then `~/Android/Sdk`, and refuses any other jar: bytes
  that do not match the pin exit non-zero with no report.
- The scanner is pure Python (standard library only).  It decodes every class
  file in the jar (constant pool, member tables, descriptors) without
  initializing classes or touching a JVM.  It counts public and protected
  types, constructors, methods and fields.  Synthetic members, bridge
  methods, `<clinit>` and the five package-private annotation stubs shipped
  in the jar are not public API and stay uncounted.
- Metric semantics: `total` includes all 99,518 pinned API elements.
  `verified` counts individual fields, methods and types whose Java expressions
  match javac and execute successfully on ZX, native and portable runtimes.
  All three paths must agree. Inventory decoding adds no passing credit.
- The C99 Java frontend resolves public and protected static final `ConstantValue` fields
  for strings and primitive types. For 242 `long` fields within the exact
  numeric range, probes compare the field to a Java long literal. The 28
  larger magnitudes use exact signed decimal text in the inventory and
  integer literals with a `bigint` representation in the generated code.
  The probe compares each field’s decimal expansion with javac, including
  both signed 64-bit limits. This measures field access and string conversion.
  General `long` arithmetic and local variable storage outside the safe
  integer range are outside the scope of this check. The sorted index joins
  25,697 directly accessible SDK-only constants with the JDK table. The two
  APIs share 669 fields. A further 294 public constants declared in protected
  interfaces are accessible through 2,865 inherited names. The scanner follows
  superclass and interface paths, accounts for hiding, and rejects ambiguous
  origins. Every public access path must agree for a declaration to pass once.
  Another 34 protected constants require readers in their declaring packages.
  The generated readers compare the actual SDK fields and expose a boolean
  for each assertion. The JVM runs the entry point outside `java.*`. The
  four protected constants from `java.io` and `java.security` are inlined
  by javac without loading classes in those reserved namespaces. The report
  includes the digest of each reader source alongside the entry point.
  This test covers package access. Subclass access from other packages is untested.
  Regenerate the index after changing `tests/coverage/java/constants.tsv`. Fully qualified names,
  explicit class imports, package wildcard imports and static imports resolve
  to their pinned values while retaining the declared Java type. Generate
  `src/compiler/shared/jvm/tables.bin` and its digest for constants, types, enums and callbacks
  with `python3 tests/coverage/android/constants.py`. Add `--check` to verify them against the pinned Android SDK and JDK.
- The behavior runner generates comparison programs from the pinned jar and
  compiles them independently with javac against that jar. Each field has its
  own assertion and backend outcomes. For batches outside `android.*`, javac
  uses the pinned jar as its boot class path so java.base cannot mask SDK fields.
  ConstantValue probes run without `android.jar` on the reference JVM. Imports and
  fully qualified access alternate between batches.
- Type probes load the pinned jar without initializing the classes. The JVM
  and Ziran each have to load the binary name through the class loader,
  confirm class identity, return the correct binary name and
  modifiers, and reject `null` as an instance. Nested modifiers come from
  `InnerClasses`. The 5,182 public classes outside `java.*` compare the
  result against the corresponding class literal.
  For the 33 protected nested classes, the caller uses its own loader to
  resolve a literal binary name and checks identity against a second lookup
  through the loaded class. Direct source access remains restricted.
  `SdkProbeLoader.java` loads each generated probe and resolves SDK types
  directly from the pinned jar. It checks the code source and bypasses host
  delegation for `javax.*` and XML packages. The JVM reserves `java.*`.
  For 1,084 of those 1,220 classes, `--java-types` uses temporary module patches
  from the pinned SDK. `JavaTypeLoader` checks the module name and bytes of
  each class before invoking the probe. It reads resolved `file:` resources
  directly so it can also check the Android definitions of `URLConnection`
  and `JarFile` without invoking their stubs. The probe resolves the class through
  its own loader because the target may have a null bootstrap loader.
  The ordinary patch covers 1,061 types, including `AllPermission`, which
  the JVM needs to initialize its digest provider in the separate patch.
  That `java.base` patch covers 23 more types, including `Iterable`,
  `ZipFile` and its dependencies. For these classes the
  generator hashes each original entry in the pinned jar before launching the
  JVM. The loader compares the resolved class bytes to those SHA-256 digests
  without calling the Android ZIP stubs. These checks cover type identity only.
  The 136 remaining types are excluded from these batches, including classes
  needed for JVM startup, patch loading and verification. `java-types/bootstrap.py`
  records the exclusions for the additional java.base packages. `java.security.acl`
  is exported only for the reference probe because JDK 21 no longer supplies it.
  Run `python3 tests/coverage/android/java-types/sdk_profile.py` to check the
  Android java.* type table or add `--write` to regenerate it from the pinned jar.
  A class loaded at startup can still use the SDK definition when the JVM
  needs only its identity. The probe verifies every patched class against
  the jar before use. It resolves the two protected certificate representation
  classes by binary name and checks repeat lookup, name, modifiers and null
  instance testing without granting source access to a protected literal.
  Android class modifiers follow the selected profile, including the final
  flag on `java.awt.font.NumericShaper.Range`.
  These probes never invoke Android stub methods. They do not measure an
  Android device's framework class loader, constructors or method behavior.
- `--enums` selects 1,172 fields and 328 generated methods across 164 enums.
  The first 13 non-module entries exercise both nested `javax.net.ssl.SSLEngineResult`
  enums. Their field order and membership differ from JDK 21. The runner sets
  `ZIRAN_JAVA_ENUM_SDK=android-37.0` for these shared names and records the
  profile in reports and benchmarks. With the setting unset or set to `jdk-21`,
  the compiler uses JDK ordering for shared names. `android.*` enums always
  use the Android table. `--java-enums` isolates 482 fields and 102 methods
  in 51 `java.*` enums. Each JVM starts with those unmodified class files from
  the pinned jar in temporary `java.base`, `java.desktop` and `java.sql` module
  patches. The loader checks each selected class resource against the pinned
  bytes and rejects unpatched host classes. The regular loader calls a
  `TimeUnit` stub, so a separate JVM verifies the pinned `TimeUnit.class`
  digest before testing all seven fields, `values()` and `valueOf()`. The SDK
  orders the constants alphabetically, while the JDK orders them by duration.
  `java-types/TimeUnitProbe.java` checks both profiles. HotSpot needs a private
  `VarHandle.AccessMode.COUNT` field at startup, so that enum remains untested.
  Enum checks add no type credit.
  An isolated JVM loads the pinned jar and executes the
  same assertions as ZX. Fields must return the expected name and ordinal.
  `values()` must return distinct arrays with every member in order, and
  `valueOf(String)` must return the matching singleton for every declared name.
  Ordering is specific to this SDK jar. Device ordering and invalid lookups
  are outside the scope of these measurements.
- `--callbacks` executes 1,194 abstract methods through 535 public Android
  interfaces with app-defined receivers. Each call must select the correct
  implementation, deliver its arguments and return the expected result.
  See [callback contracts](callbacks/README.md) for scope and limitations.
  Combine `--java-types --callbacks` to run both groups. The original eight
  batches in `tests/benchmarks/coverage/android-dispatch.json` used 357 Java types.
- `--shared-callbacks` executes 695 methods on 90 `javax.*` and `org.*` interfaces
  using the Android SDK profile. The isolated loader resolves the SDK definitions
  even when the host JDK provides the same interface. Combine with `--callbacks`
  to include both sets. The full run selects both automatically.
- `--java-callbacks` calls 701 abstract methods on 169 `java.*` interfaces.
  The JVM loader verifies each imported interface against its patched SDK
  class bytes. The probes use app receivers and exclude the lambda group.
  The probes exercise enum arguments and results, variable arguments passed
  as arrays, covariant returns and live `Callable` objects. Only declared
  interface calls receive credit. `tests/benchmarks/coverage/android-java-callbacks.json`
  records the earlier 695 methods in 18 batches. This focused run retains all 99,518
  inventory entries and leaves every other entry untested.
- `--functions` invokes all 41 abstract methods declared by `java.util.function`
  interfaces and six methods declared by `Comparator`, `Runnable`, `Callable`,
  `Filter` and `PropertyChangeListener`. The JVM supplies lambda linkage.
  Both `javac` and `java` patch `java.base`, `java.desktop` and `java.logging`
  with the selected SDK interfaces. The loader checks their bytes
  against the pinned jar before dispatch. Probes exercise ordered arguments,
  consumer mutations, predicate outcomes and typed results. Default methods
  and inherited declarations receive no credit from these calls.
- `python3 -B tests/coverage/android/annotations/view_debug.py` checks all 16
  elements of four `ViewDebug` runtime annotations on a field and a method.
  It compares 40 interface calls in the compiled probe with the pinned SDK
  descriptors, then runs the probe with `SdkProbeLoader`. The checks cover
  defaults, explicit values, nested mappings and defensive array copies.
  These reference checks remain outside measured coverage while ZX lacks
  the field and method reflection needed to read the annotations.
- `python3 -B tests/coverage/android/annotations/metadata.py` checks nine
  Java and Dalvik annotation elements in 16 calls. `JavaTypeLoader` checks
  the SDK bytes for four annotations and both supporting enums. The JVM
  class-loading log must identify the pinned jar for both Dalvik annotations.
  The probe checks deprecation defaults, retention, target order, repeatable
  containers and parameter types. ZX rejects the nested annotation declaration,
  so these results are reference-only.
- `python3 -B tests/coverage/android/annotations/source_annotations.py` reads
  the remaining six annotation elements during `javac` processing. It checks
  class and field values for `SuppressLint`, `TargetApi`, `SuppressWarnings`
  and `Generated`. Only the first two should survive in the class file as
  runtime-invisible annotations. These 12 calls test compiler behavior.
  They earn no runtime coverage credit.
- Reference access failures stay untested. Ziran compilation or execution
  failures fail the affected entries. All other APIs remain untested.
- The compiler and runtimes use a fixed set of headers and SDK imports for the
  measurement. `ZIRAN_ROOT` points at the captured modules and C99 headers.
  The runner verifies their paths and bytes before and after execution and
  records their digest in both the report and benchmark. The Java driver and
  Android probe sources must stay unchanged throughout the run. Check import
  isolation with `node tests/coverage/android/imports.test.ts`.
  Sources are regenerated
  deterministically. The report records each executed probe's hash and API
  IDs. The website uses the same report for the ring and searchable inventory.

Current inventory: 6435 types, 5645 constructors, 54641 methods and 32797
fields - 99518 elements across 299 packages in 6440 class files.

Scanner cross-validation used before trusting these numbers:

- JDK reflection over a `URLClassLoader` on the jar agrees with the decoded
  member tables for every class the JVM actually loads from the jar.  The
  6206 loadable classes match exactly, per kind.
- For names the JVM delegates to the host JDK (`java.*`, `javax.*`,
  `org.xml.*`, `org.w3c.*`) reflection and classpath `javap` silently measure
  the host JDK, not this jar.  The scanner reads jar bytes directly; `javap`
  on extracted class files (for example `java.io.InvalidObjectException`,
  which has 1 constructor in the jar) confirms the decoded tables.  The 17
  prohibited-package classes the JVM refuses to load are likewise counted
  from their real bytes.

`--refresh-pin` recomputes the hash and reference counts from the installed
jar after an explicit platform bump in `pin.json`; it refuses to pin a jar
that fails decode validation.

## Full SDK measurement and benchmarks

Run `node tests/coverage/android/behavior.ts --report "$TMPDIR/android-full.json" --benchmark tests/benchmarks/coverage/android-full.json`.
The recorded 143-batch run verified 37,130 of 99,518 entries with no failures.
It covered 26,694 constant fields, 1,172 enum fields, 6,299 class identities,
328 generated enum methods, 2,590 callback methods and 47 function methods.
The benchmark records the probe source digests, execution artifacts and nine
samples from the same run as the recorded results. Check them with
`python3 scripts/test_site_android.py`.

The remaining 62,388 entries include 136 types, 4,931 fields, 5,645 constructors
and 51,676 methods. In the pinned jar, all of those constructors and 46,799 of
those methods end in a `RuntimeException("Stub!")` throw. Of the other methods,
3,652 are abstract, 1,223 are native and two are the generated enum methods
on `VarHandle.AccessMode` described above. Inspecting bytecode
or observing a stub throw earns no coverage credit.

Run `python3 tests/coverage/android/reference_scope.py` to reproduce the
classification. It matches the exception class, constructor descriptor and
message in the final throw sequence. The 52,444 stub bodies leave at most
47,074 entries outside that group. Reaching 49,759 verified entries (50%)
requires an executable API 37 reference for at least 2,685 of those stubs,
even if every other entry could be verified. API 28 device results stay separate.

The runner rechecks source hashes every eight batches and before writing
results. These checks run outside the timed executor loops.

### Frozen import checks

The frozen snapshot includes Java's `calendar.c` and `numeric.c` guest
sources, `modules/time/gregorian.h`, Java bindings and the operator and
regular expression dependencies used by larger constant batches. The current
run retained all 37,052 previous passes, including the original 421 additional
methods. It added 43 Android callbacks, 29 SAX callbacks and six Java callbacks.
The report
and timing file both record the hashes of the 23 isolated Java class files. The report
validator compares the batch with the pinned jar's ordered name and digest
pairs. The callback verifier inspects the compiled invocation descriptors
before the runner writes results. The benchmark and report must both match
the digest recomputed from the captured imports.

## Focused SDK measurement and benchmarks

Run `node tests/coverage/android/behavior.ts --additional --report "$TMPDIR/android-additional.json" --benchmark tests/benchmarks/coverage/android-sdk.json`
to exercise non-long fields beyond the original `android.*` int and string set.
Use `--long` to isolate exact long constants and `--types` to isolate class
behavior. Save each focused benchmark separately, e.g. `android-long.json`
and `android-types.json` in `tests/benchmarks/coverage`. The checked-in
`android-types-sample.json` records the initial 160-class run before the
addition of isolated `javax.*` and XML probes. Reproduce the isolated batch
in `android-isolated.json` with `--types --limit 320`. Use `--protected`
for the 33 binary-name lookups recorded in `android-protected.json` and
`--inherited` for the provider columns in `android-inherited.json`.
Use `--package-fields` to reproduce `android-package-fields.json` for the
34 protected fields in five packages. Use `--java-enums` to reproduce the
module checks in `android-java-enums.json`. This five-batch measurement
verified 584 entries across all four executors. The full report includes all
584 entries, including seven `TimeUnit` fields and two generated methods.
The focused report retains all 99,518 entries and leaves every other row
untested. It cannot replace a full measurement. Omit `--additional` to time
all supported fields and classes. Full runs use batches of up to 640 fields
or 320 classes. Inherited fields run in groups of 80 because one check can
exercise many access paths. Each batch warms up once and runs nine more times
with rotating executor order. Every output must match the reference.
Samples sum process launch through exit including stdout across batches.
Compilation is excluded. javac may fold constant comparisons, so these are
whole-program timings, not the cost of a runtime field lookup.

See [NDK math behavior](../compatibility/ndk.md) for native comparisons.

## Bluetooth and Sleep

Run `node tests/coverage/android/behavior.ts --bluetooth --report "$TMPDIR/bluetooth.json"`
for a separate `android-bluetooth` report. The denominator includes every pinned
`android.bluetooth` type and member, including subpackages. The same constant, type,
enum and callback checks as the full suite earn credit once per verified entry.
Callback probes supply null for framework objects and concrete primitive arrays. The current
Bluetooth inventory has no enum probes.

`BleHeartRate.java` exercises [Heart Rate Service 1.0, §3.1.1](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/HRS_v1.0/out/en/index-en.html)
notifications as signed Java `byte[]` values, using Sleep’s packet conventions. The
JVM and three ZX paths must agree with explicit BPM and RR values for narrow and
wide readings, optional energy, multiple intervals, and rejected packets. The 2,579
packet checks include every flag byte at lengths 1 through 10 with a fixed payload.
An independent table enumerates valid layouts and exact RR words. Sleep
excludes lost contact, reserved flags and readings outside 1–300 BPM. A sequence of
notifications also checks Sleep’s elapsed-time rows, oldest-first RR ticks, the
ten-second limit for BPM-only samples, and continuity after lost contact, repeated
timestamps and suppressed samples. Following contact loss, the first valid
BPM-only sample starts a new chart segment even inside the ten-second window.
Battery Level (0x2A19) checks all 256 single-byte values and rejects missing
and extra bytes. The report separates packet, battery and stream cases from
SDK credit. These host checks do not test radio access, scanning, GATT
callbacks, storage or an installed app.

Add `--moto` to the focused Bluetooth command for a separate API 28 comparison.
`BleConfiguration.java` checks the two bytes of each client configuration value,
shared array identity, mutation isolation and Bluetooth address validation. The
API 37 SDK stub initializes the arrays to null and throws from the address method.
The runner compiles against that SDK, uses Build Tools 37.0.0 to produce DEX and
runs it on the attached Moto e6 play under the shared device lock. It removes the
temporary DEX and ART files on exit. The same source must match on all three ZX
paths. `motoConfiguration` records the four API IDs separately, with no credit
against API 37. No app is installed and no Bluetooth radio is used.
