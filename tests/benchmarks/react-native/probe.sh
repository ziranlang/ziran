#!/bin/sh
set -eu
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
bt=$sdk/build-tools/37.0.0
jar=$sdk/platforms/android-37.0/android.jar
mkdir -p classes dex
javac --release 17 -classpath "$jar" -d classes "$(dirname "$0")/GridProbe.java"
"$bt/d8" --release --lib "$jar" --min-api 26 --output dex classes/org/ziranlang/grid/GridProbe.class
for target in react zx; do
  cat > AndroidManifest.xml <<MANIFEST
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="org.ziranlang.grid.$target.probe">
  <application android:allowBackup="false" />
  <instrumentation android:name="org.ziranlang.grid.GridProbe" android:targetPackage="org.ziranlang.grid.$target" />
</manifest>
MANIFEST
  "$bt/aapt2" link -I "$jar" --manifest AndroidManifest.xml --min-sdk-version 26 --target-sdk-version 35 -o "$target.probe.apk"
  zip -qj "$target.probe.apk" dex/classes.dex
  "$bt/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-pass pass:android "$target.probe.apk"
done
