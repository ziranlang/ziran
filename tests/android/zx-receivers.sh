#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
export ZIRAN_ROOT=$PWD
compiler=${BUILD_DIR:-build}/ziran-compile
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cat > "$work/AndroidManifest.xml" <<'XML'
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.example.clock">
    <application android:name=".ClockApp">
        <receiver android:name=".AlarmReceiver" android:exported="false" />
        <receiver android:name="Bedtime" android:exported="false" />
        <receiver android:name="org.example.clock.Open" android:exported="true" />
    </application>
</manifest>
XML
cat > "$work/handler.ts" <<'TS'
export function AndroidBroadcastService(request: string): string {
    return request.length > 0 ? "done" : "error";
}
export function AndroidBroadcastServiceFrame(): boolean { return false; }
TS
generate() {
    python3 -B android/receivers.py "$compiler" "$work/app.zx" "$work/AndroidManifest.xml" "$work" "$1" "${application:-}"
}
reject() {
    if generate "$1" > "$work/log" 2>&1; then exit 1; fi
    grep -F "$2" "$work/log" >/dev/null
    test ! -e "$work/services.java"
}
receivers=org.example.clock.AlarmReceiver,org.example.clock.Bedtime
reject org.example.clock.Open 'private manifest receiver'
reject org.example.clock.Missing 'private manifest receiver'
reject "$receivers,$receivers" 'Duplicate ZX'
reject ../invalid 'Invalid ZX'
"$compiler" source tests/registry/probe/probe.ts -o "$work/app.zx"
reject "$receivers" 'require AndroidBroadcastService'
printf '%s\n' 'export function AndroidBroadcastResultService(): boolean { return true; }' >> "$work/handler.ts"
"$compiler" source "$work/handler.ts" -o "$work/app.zx"
reject "$receivers" 'require AndroidBroadcastResultService'
sed -i '$d' "$work/handler.ts"
"$compiler" source "$work/handler.ts" -o "$work/app.zx"
application=org.example.clock.Wrong
reject "$receivers" 'distinct manifest application'
application=org.example.clock.ClockApp
reject "$receivers" 'require AndroidApplicationService'
printf '%s\n' 'export function AndroidApplicationService(name: string): string { return "ready"; }' >> "$work/handler.ts"
"$compiler" source "$work/handler.ts" -o "$work/app.zx"
generate ''
test "$(wc -l < "$work/services.java")" -eq 1
unset application
generate "$receivers"
test "$(wc -l < "$work/services.java")" -eq 3
javac -J-XX:ActiveProcessorCount=1 -J-Xmx256m --release 11 -encoding UTF-8 \
    -classpath "${ANDROID_HOME:-$HOME/Android/Sdk}/platforms/android-36/android.jar" \
    -d "$work/classes" android/java/com/ziran/app/*.java @"$work/services.java"
for name in ClockApp AlarmReceiver Bedtime; do
    test -s "$work/classes/org/example/clock/$name.class"
done
echo 'PASS private receiver validation, ZX handler exports and Android host classes'
