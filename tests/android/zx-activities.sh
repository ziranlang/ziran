#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
export ZIRAN_ROOT=$PWD
compiler=${BUILD_DIR:-build}/ziran-compile
work=$(realpath "$(mktemp -d)")
trap 'rm -rf "$work"' EXIT
manifest=$work/AndroidManifest.xml
cat > "$manifest" <<'XML'
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.example.clock">
    <application android:name=".App">
        <activity android:name=".Main" android:exported="true" android:launchMode="singleTop">
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
            </intent-filter>
        </activity>
        <activity android:name="Ringing" android:exported="false" />
        <activity-alias android:name=".Alias" android:targetActivity=".Main" android:exported="true" />
        <activity android:name=".Implicit" />
        <service android:name=".Worker" android:exported="false" />
        <receiver android:name=".Receiver" android:exported="false" />
    </application>
</manifest>
XML
app=org.example.clock
generate() {
    python3 -B android/receivers.py "$compiler" "$work/app.zx" "$manifest" "$work" '' '' '' "$1"
}
reject() {
    if generate "$1" > "$work/log" 2>&1; then
        echo "unexpected acceptance of $1" >&2
        exit 1
    fi
    grep -F "$2" "$work/log" >/dev/null
    test ! -e "$work/services.java"
    test ! -e "$work/receivers"
}
reject '.Main' 'Invalid ZX'
reject "$app.Main,$app.Main" 'Duplicate ZX'
reject "$app.Missing" 'manifest activity'
reject "$app.Implicit" 'explicit android:exported'
for other in App Alias Worker Receiver; do
    reject "$app.$other" 'Duplicate ZX'
done
reject com.ziran.app.ZxActivity 'Reserved Android host'
sed '/<activity android:name="Ringing"/p' "$manifest" > "$work/duplicate.xml"
manifest=$work/duplicate.xml
reject "$app.Ringing" 'Duplicate Android activity'
manifest=$work/AndroidManifest.xml
cat > "$work/Screen.kt" <<'KT'
package org.example.clock
import androidx.activity.ComponentActivity
class Main : ComponentActivity()
class Ringing : ComponentActivity()
KT
compile() {
    "$compiler" source "$work/$1" -o "$work/app.zx"
}
echo 'export function AndroidCurrentActivityService(): string { return ""; }' > "$work/bad.ts"
compile bad.ts
generate ""
test ! -s "$work/services.java"
rm "$work/services.java"
reject "$app.Main" 'require an imported AndroidCurrentActivityService'
echo 'import { AndroidCurrentActivityService } from "./Screen.kt"; export function main(): void { AndroidCurrentActivityService(() => {}); }' > "$work/hidden.tsx"
compile hidden.tsx
generate "$app.Main"
test "$(wc -l < "$work/services.java")" -eq 1
test ! -e "$work/receivers/org/example/clock/Ringing.java"
rm "$work/services.java"
echo 'export { AndroidCurrentActivityService } from "./Screen.kt";' > "$work/public.tsx"
compile public.tsx
generate "$app.Main,$app.Ringing"
for name in Main Ringing; do
    source=$work/receivers/org/example/clock/$name.java
    grep -Fx "$source" "$work/services.java"
    grep -Fx "public final class $name extends com.ziran.app.ZxActivity {}" "$source"
done
test "$(wc -l < "$work/services.java")" -eq 2
