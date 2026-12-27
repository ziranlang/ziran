# Sleep dependencies

`check.py` inventories source imports and manifest declarations. To inspect actual
symbolic member references after Kotlin, Compose and KSP compilation, run the
normal `./gradlew --offline --max-workers=1 compileDebugKotlin` in `kryon/sleep`.
Then run these commands in Ziran, using the installed Android 36 and pinned 37.0 SDKs.

```sh
python3 -B tests/coverage/android/sleep-host/test_linkage.py
python3 -B tests/coverage/android/sleep-host/linkage.py ../../kryon/sleep/build/tmp/kotlin-classes/debug --output "$TMPDIR/sleep-linkage.json"
```

The report identifies the input class bytes and both jars by digest. Every
external method, constructor, interface method and field reference includes its
JVM descriptor and referring classes. For Android owners only, look up visible
declarations by exact name and descriptor, retaining inherited candidates. More
than one owner can refer to one declaration. Review missing and ambiguous
matches separately. This does not implement JVM resolution or access checks.

These are static dependencies before shrinking and desugaring. The report
excludes references whose symbolic owner is in the app package, including
inherited calls through app classes. It cannot see inlined constants, reflective
lookups, type-only references or calls inside external dependencies. It adds no
behavior credit. Run the Android behavior suite for executable evidence.

Run `python3 -B tests/coverage/android/sleep-host/intersection.py ../../kryon/sleep/build/tmp/kotlin-classes/debug --output "$TMPDIR/sleep-android.json"`
to group the current behavior report by the declarations required by Sleep.
Use `--report FILE` for a specific complete local behavior inventory. This
validates the original report with the site validator. Count a declaration once
across callers and inherited aliases. Review unresolved references separately,
including disagreements between SDK versions. A report status describes only
the existing Android probe. It does not certify that the app can call it.

## Compare Bluetooth handling with the app

After `compileDebugKotlin`, run the following from the SDK root with JDK 21.
Use the Kotlin standard library from the same Gradle dependency resolution.

```sh
tests/coverage/android/sleep-host/heart-parity.sh ../../kryon/sleep \
    "$HOME"/.gradle/caches/modules-2/files-2.1/org.jetbrains.kotlin/kotlin-stdlib/2.3.20/*/kotlin-stdlib-2.3.20.jar
```

This JVM check feeds identical bytes to Sleep's compiled Kotlin implementation
and the Java probe in `behavior.ts`. It checks all flag bytes at ten packet
lengths, an empty packet, every 16-bit pulse with two layouts, battery levels,
contact loss and recording continuity. It does not run GATT, exercise a radio,
or add Android SDK passes. The separate Bluetooth coverage command compares
the Java probe on the ZX backends using its own smaller set of inputs.

## Exercise Room SQL through the ZX SQLite adapter

Run `python3 -B tests/coverage/android/sleep-host/room.py ../../kryon/sleep` after
`compileDebugKotlin`. Use this checkout's `build/libzx.a`, a C compiler and the
SQLite headers and library under `$SQLITE_HOME` (default `~/.local/sqlite3`).
Only temporary databases are used.

For each exported schema the test populates every column and applies the SQL
from the corresponding KSP migration chain through `sqlite.openAt`. It runs
Store's note update with bound text and a millisecond timestamp, reads the row
through the adapter, rolls back, reopens, repeats with commit and reopens again.
It compares table definitions, default values, database version, Room identity
and every stored field against an independent database built from the exported
target schema. It checks the actual Linux adapter, without compiling Room's
Kotlin callbacks or verifying Android lifecycle and Flow behavior.
