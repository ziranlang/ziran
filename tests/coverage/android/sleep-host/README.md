# Sleep dependencies

`check.py` inventories source imports and manifest declarations. To inspect actual
symbolic member references after Kotlin, Compose and KSP compilation, run the
normal `./gradlew --offline --max-workers=1 compileDebugKotlin` in `kryon/sleep`.
Then run these commands in Ziran, using the installed Android 36 and pinned 37.0 SDKs.

```sh
python3 -B tests/coverage/android/sleep-host/test_linkage.py
python3 -B tests/coverage/android/sleep-host/linkage.py ../kryon/sleep/build/tmp/kotlin-classes/debug --output "$TMPDIR/sleep-linkage.json"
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

Run `python3 -B tests/coverage/android/sleep-host/intersection.py ../kryon/sleep/build/tmp/kotlin-classes/debug --output "$TMPDIR/sleep-android.json"`
to group the current behavior report by the declarations required by Sleep.
Use `--report FILE` for a specific complete local behavior inventory. This
validates the original report with the site validator. Count a declaration once
across callers and inherited aliases. Review unresolved references separately,
including disagreements between SDK versions. A report status describes only
the existing Android probe. It does not certify that the app can call it.
