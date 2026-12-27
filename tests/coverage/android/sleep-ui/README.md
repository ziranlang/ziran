# Sleep AndroidX dependencies

`check.py` checks the reviewed source inventory. Resolve member references
separately, using the same Sleep checkout for both steps. From the SDK root run

```sh
manifest=$(mktemp)
trap 'rm -f "$manifest"' EXIT
script="$PWD/tests/coverage/android/sleep-ui/artifacts.gradle"
(cd ../../kryon/sleep && ./gradlew --offline --max-workers=1 -I "$script" \
  -PsleepUiManifest="$manifest" compileSmoothKotlin sleepUiArtifacts)
python3 -B tests/coverage/android/sleep-ui/test_resolve.py "$manifest"
python3 -B tests/coverage/android/sleep-ui/resolve.py \
  ../../kryon/sleep/build/tmp/kotlin-classes/smooth "$manifest" --output "$TMPDIR/sleep-ui.json"
```

The temporary manifest contains local paths. The report records artifact hashes,
module versions, a digest of the pre-D8 app classes and callers for each distinct
AndroidX member reference. The scanner follows AndroidX bases across runtime
AARs and JARs and retains compiler-generated bridges. Missing and ambiguous
matches fail the check. It does not check JVM visibility, reflective accesses,
transitive calls from library bodies or ZX behavior. Android framework references
are checked separately by `../sleep-host/intersection.py`.
