#!/bin/sh
set -eu

build=$1
sdk=$2
manifest=$3
res=$4
target=$5
version_code=$6
version_name=$7
signing=$8
output=$9
shift 9
package=$1
bundle=$2
minimum=${3:-21}
gradle=${ZIRAN_ANDROID_GRADLE:-gradle}
project=$build/gplay
mkdir -p "$project/src/main/res" "$project/src/main/java" "$(dirname "$output")"
cp android/gplay/*.gradle "$project/"
cp -R android/res/. "$project/src/main/res/"
if [ -n "$res" ]; then cp -R "$res"/. "$project/src/main/res/"; fi
cp -R android/java/. "$project/src/main/java/"
if [ "${ZIRAN_ANDROID_INPUT_TIMING:-0}" = 1 ]; then
    sed 's/ENABLED = false/ENABLED = true/' \
        android/java/com/ziran/app/InputTiming.java \
        >"$project/src/main/java/com/ziran/app/InputTiming.java"
fi
node --input-type=module - "$build/services.java" "$project/src/main/java" <<'JS'
import fs from 'node:fs';
import path from 'node:path';
const [list, destination] = process.argv.slice(2);
for (const source of fs.readFileSync(list, 'utf8').split('\n').filter(Boolean)) {
    const text = fs.readFileSync(source, 'utf8');
    const namespace = /^\s*package\s+([\w.]+)\s*;/m.exec(text)?.[1];
    if (!namespace) throw Error(`missing package declaration in ${source}`);
    const directory = path.join(destination, ...namespace.split('.'));
    fs.mkdirSync(directory, {recursive: true});
    fs.copyFileSync(source, path.join(directory, path.basename(source)), fs.constants.COPYFILE_EXCL);
}
JS
package=$(node --input-type=module - "$manifest" "$project/src/main/AndroidManifest.xml" "$package" <<'JS'
import fs from 'node:fs';
const [source, destination, override] = process.argv.slice(2);
const text = fs.readFileSync(source, 'utf8');
const manifest = /<manifest\b[^>]*>/.exec(text)?.[0];
if (!manifest) throw Error(`missing manifest header in ${source}`);
const declaration = /\s+package\s*=\s*(['"])([\w.]+)\1/.exec(manifest);
const id = override || declaration?.[2];
if (!id || !/^[a-zA-Z][\w]*(\.[a-zA-Z][\w]*)+$/.test(id)) throw Error('invalid Android application ID');
const withoutPackage = declaration ? text.replace(manifest, manifest.replace(declaration[0], '')) : text;
// The Gradle build type controls debugging for both the APK and the bundle.
const staged = withoutPackage.replace(/<application\b[^>]*>/, tag =>
    tag.replace(/\s+android:debuggable\s*=\s*(['"])(?:true|false)\1/, ''));
fs.writeFileSync(destination, staged);
process.stdout.write(id);
JS
)
# Gradle links resources under the application ID.
rm -f "$project/resources.ids"
if [ -f "$build/resources.ids" ]; then
    sed "s/^[^:]*:/$package:/" "$build/resources.ids" >"$project/resources.ids"
fi
if [ -n "$bundle" ]; then
    task=bundleRelease
    artifact=bundle/release/ziran-play-release.aab
elif [ "$signing" = unsigned ]; then
    task=assembleRelease
    artifact=apk/release/ziran-play-release-unsigned.apk
else
    task=assembleDebug
    artifact=apk/debug/ziran-play-debug.apk
fi
export ANDROID_HOME="$sdk" ANDROID_SDK_ROOT="$sdk"
"$gradle" -p "$project" --no-daemon --max-workers=2 "$task" \
    -Pandroid.useAndroidX=true "-PappId=$package" "-PsourceNamespace=${ZIRAN_ANDROID_NAMESPACE:-$package}" \
    "-PminSdkVersion=$minimum" "-PtargetSdkVersion=$target" "-PappVersionCode=$version_code" \
    "-PappVersionName=$version_name" "-Pedition=${ZIRAN_ANDROID_EDITION:-standard}" >&2
cp "$project/build/outputs/$artifact" "$output"
printf '%s\n' "$package"
