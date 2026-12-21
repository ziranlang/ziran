#!/usr/bin/env bash
# Offline host test. Requires JDK 21, Android SDK 36 and cached Robolectric 4.16
# dependencies (Gradle modules and Maven's instrumented SDK jars below).
set -euo pipefail
cd "$(dirname "$0")/../.."
sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
android=$sdk/platforms/android-36/android.jar
cache=${GRADLE_USER_HOME:-$HOME/.gradle}/caches/modules-2/files-2.1
images=$HOME/.m2/repository/org/robolectric/android-all-instrumented
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

require_file() {
    if [[ ! -f $1 || $# != 1 ]]; then
        echo "Expected one cached dependency at $1" >&2
        exit 1
    fi
}
require_file "$android"
for version in 9-robolectric-4913185-2-i7 14-robolectric-10818077-i7 16-robolectric-13921718-i7; do
    image=$images/$version/android-all-instrumented-$version.jar
    require_file "$image"
    ln -s "$image" "$work/"
done

classpath=$work
for module in androidx.test/monitor/1.8.0 androidx.test.espresso/espresso-idling-resource/3.7.0; do
    aar=("$cache/$module"/*/*.aar)
    require_file "${aar[@]}"
    jar=$work/$(basename "${module%/*}").jar
    unzip -p "${aar[0]}" classes.jar > "$jar"
    classpath+=:$jar
done
for module in org.robolectric/{annotations,junit,nativeruntime,pluginapi,plugins-maven-dependency-resolver,resources,robolectric,sandbox,shadowapi,shadows-framework,utils,utils-reflector}/4.16 \
    org.robolectric/nativeruntime-dist-compat/1.0.18 org.ow2.asm/{asm,asm-analysis,asm-commons,asm-tree,asm-util}/9.9 \
    com.google.guava/{guava/33.4.8-jre,failureaccess/1.0.3} javax.inject/javax.inject/1 \
    javax.annotation/javax.annotation-api/1.3.2 org.bouncycastle/bcprov-jdk18on/1.81 \
    org.conscrypt/conscrypt-openjdk-uber/2.5.2 com.almworks.sqlite4java/sqlite4java/1.0.392 \
    junit/junit/4.13.2 org.hamcrest/hamcrest-core/1.3; do
    artifact=${module#*/}
    jar=("$cache/$module"/*/"${artifact%/*}-${artifact##*/}.jar")
    require_file "${jar[@]}"
    classpath+=:${jar[0]}
done
mapfile -t sources < <(find android/java -name '*.java' ! -name LoveActivity.java | sort)
javac -proc:none -d "$work" -cp "$android:$classpath" "${sources[@]}" tests/android/LongEditorTest.java \
    tests/android/ParagraphBackspaceTest.java tests/android/AutofillTest.java
java -Xmx768m -Drobolectric.offline=true -Drobolectric.dependency.dir="$work" \
    -cp "$classpath:$android" org.junit.runner.JUnitCore com.ziran.app.LongEditorTest \
    com.ziran.app.ParagraphBackspaceTest com.ziran.app.AutofillTest
