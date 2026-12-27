#!/bin/sh
# First compile the real app with Gradle. Pass its root and the matching Kotlin stdlib jar.
set -eu
app=${1:?Sleep checkout required}
stdlib=${2:?Kotlin stdlib jar required}
classes="$app/build/tmp/kotlin-classes/debug"
source="$app/src/main/java/xyz/waozi/sleep/Heart.kt"
for name in HeartKt HeartMeasurement HeartStream; do
    file="$classes/xyz/waozi/sleep/$name.class"
    if [ ! -f "$source" ] || [ ! -f "$file" ] || [ "$source" -nt "$file" ]; then
        echo "Rebuild Sleep with compileDebugKotlin before checking $name" >&2
        exit 1
    fi
done
here=$(dirname "$0")
work=$(mktemp -d "${TMPDIR:?}/sleep-heart.XXXXXXXX")
trap 'rm -rf "$work"' EXIT
javac -J-XX:ActiveProcessorCount=1 -J-Xmx128m --release 21 -proc:none -cp "$classes:$stdlib" -d "$work" \
    "$here/../BleHeartRate.java" "$here/SleepHeartParity.java"
java -XX:ActiveProcessorCount=1 -Xmx64m -cp "$work:$classes:$stdlib" SleepHeartParity
