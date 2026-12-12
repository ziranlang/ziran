#!/bin/sh
set -eu
# Run in an empty scratch directory. Both apps and the probe share the local SDK debug key.
src=$(realpath "$(dirname "$0")")
root=$(realpath "$src/../../..")
out=$PWD
export ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}
abi=$1
npm pack @react-native-community/template@0.88.1 --silent
tar xzf react-native-community-template-0.88.1.tgz
cd package/template
cp "$src/App.tsx" "$src/grid.ts" .
npm install --prefer-offline --no-audit --no-fund --no-package-lock
cd android
sed -i 's/27.1.12297006/28.2.13676358/' build.gradle
sed -i 's/applicationId "com.helloworld"/applicationId "org.ziranlang.grid.react"/; s|storeFile file(.*)|storeFile file(System.getProperty("user.home") + "/.android/debug.keystore")|' app/build.gradle
sed -i 's/edgeToEdgeEnabled=true/edgeToEdgeEnabled=false/' gradle.properties
./gradlew --no-daemon --max-workers=2 -Pkotlin.compiler.execution.strategy=in-process -PreactNativeArchitectures="$abi" :app:assembleRelease
cp app/build/outputs/apk/release/app-release.apk "$out/react.apk"
cd "$root"
sed 's/android:debuggable="true"/android:debuggable="false"/' android/ZxManifest.xml > "$out/AndroidManifest.xml"
ZIRAN_ANDROID_ABIS="$abi" ZIRAN_ANDROID_MANIFEST="$out/AndroidManifest.xml" \
  ZIRAN_ANDROID_PACKAGE=org.ziranlang.grid.zx ZIRAN_ANDROID_APK="$out/zx.apk" \
  ./android/build.sh build "$src/main.tsx"
