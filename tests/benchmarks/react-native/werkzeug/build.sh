#!/bin/sh
set -eu
src=$(realpath "$(dirname "$0")")
root=$(realpath "$src/../../../..")
werk=$root/apps/waozi/werkzeug
out=$werk/build
export ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}
version=0.88.1
cache=${XDG_CACHE_HOME:-$HOME/.cache}/ziran/werkzeug-reference/$version
mkdir -p "$cache" "$out"
cd "$cache"
npm pack "@react-native-community/template@$version" --prefer-offline --silent
tar xzf "react-native-community-template-$version.tgz"
cd package/template
npm install --prefer-offline --no-audit --no-fund --no-package-lock
cp "$src/App.tsx" "$src/material.tsx" "$werk/apps/calculator/Calculator.tsx" "$werk/apps/calculator/arithmetic.ts" .
cat > metro.config.js <<'JS'
const {getDefaultConfig} = require('@react-native/metro-config');
const config = getDefaultConfig(__dirname);
config.maxWorkers = 2;
config.resolver.resolveRequest = (context, name, platform) =>
  context.resolveRequest(context, name === '@mui/material' ? './material' : name, platform);
module.exports = config;
JS
cd android
sed -i 's/27.1.12297006/28.2.13676358/' build.gradle
sed -i 's/applicationId "com.helloworld"/applicationId "org.ziranlang.werkzeug.react"/; s|storeFile file(.*)|storeFile file(System.getProperty("user.home") + "/.android/debug.keystore")|' app/build.gradle
sed -i 's/Hello App Display Name/Calculator RN/' app/src/main/res/values/strings.xml
./gradlew --no-daemon --max-workers=2 -Pkotlin.compiler.execution.strategy=in-process -PreactNativeArchitectures=x86_64,armeabi-v7a :app:assembleRelease
cp app/build/outputs/apk/release/app-release.apk "$out/calculator-react.apk"
cd "$root"
sed 's/android:debuggable="true"/android:debuggable="false"/;s/android:label="Ziran"/android:label="Calculator ZX"/' android/ZxManifest.xml > "$cache/AndroidManifest.xml"
ZIRAN_ANDROID_ABIS='x86_64 armeabi-v7a' ZIRAN_ANDROID_MANIFEST="$cache/AndroidManifest.xml" \
 ZIRAN_ANDROID_PACKAGE=org.ziranlang.werkzeug.zx ZIRAN_ANDROID_APK="$out/calculator-zx.apk" \
 ./android/build.sh build "$werk/packaging/android/calculator.tsx"
