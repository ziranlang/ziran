#!/bin/sh
# Run under the shared Moto lock, with a disposable Sleep package already installed.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
serial=$1
package=$2
shift 2
case $package in xyz.waozi.sleep.ziran|xyz.waozi.sleep.moto.debug) ;; *) exit 2 ;; esac
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
tools=$sdk/build-tools/36.0.0
jar=$sdk/platforms/android-36/android.jar
probe=org.ziranlang.sleep.snapshot
[ -z "$(adb -s "$serial" shell pm path "$probe")" ]
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
javac --release 11 -classpath "$jar" -d . "$here/Snapshot.java"
"$tools/d8" --thread-count 1 --min-api 26 --lib "$jar" --output . org/ziranlang/sleep/snapshot/*.class
cat > AndroidManifest.xml <<XML
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$probe">
    <uses-sdk android:minSdkVersion="26" android:targetSdkVersion="36" />
    <application android:allowBackup="false" />
    <instrumentation android:name=".Snapshot" android:targetPackage="$probe" />
</manifest>
XML
"$tools/aapt2" link -I "$jar" --manifest AndroidManifest.xml -o probe.apk
zip -q -0 probe.apk classes.dex
"$tools/zipalign" 4 probe.apk aligned.apk
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --out signed.apk aligned.apk
adb -s "$serial" install -t signed.apk
trap 'adb -s "$serial" uninstall "$probe"; rm -rf "$work"' EXIT
python3 -B "$here/../sleep-screens.py" "$serial" "$package" --live "$@"
