#!/bin/sh
# Builds the element cases with stock React Native for a phone.
# Usage: stock.sh setup | build. Everything it makes stays in build/rn-android.
set -eu
version=0.88.1
src=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$src/../../../../build/rn-android
mkdir -p "$app"
cd "$app"
case ${1:?setup or build} in
  setup)
    archive=$(npm pack "@react-native-community/template@$version" --silent)
    tar xzf "$archive" --strip-components=2 package/template
    rm -r "$archive" App.tsx index.js app.json ios __tests__
    npm install --no-audit --no-fund
    cat > metro.config.js <<'METRO'
const path = require("path");
const { getDefaultConfig, mergeConfig } = require("@react-native/metro-config");
module.exports = mergeConfig(getDefaultConfig(__dirname), {
  watchFolders: [path.resolve(__dirname, "../../tests/coverage/react-native")],
  resolver: { nodeModulesPaths: [path.join(__dirname, "node_modules")] }
});
METRO
    cd android
    sed -i 's/ndkVersion = ".*"/ndkVersion = "28.2.13676358"/' build.gradle
    sed -i \
      -e 's/applicationId ".*"/applicationId "org.ziran.elementcases"/' \
      -e 's|^react {|react {\n    entryFile = file("../../../../tests/coverage/react-native/android/index.js")\n    extraPackagerArgs = ["--max-workers", "2"]|' \
      app/build.gradle
    sed -i 's/HelloWorld/ElementCases/' app/src/main/java/com/helloworld/MainActivity.kt
    ;;
  build)
    cd android
    CMAKE_BUILD_PARALLEL_LEVEL=2 ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk} \
      ./gradlew --no-daemon --max-workers=2 -Pkotlin.compiler.execution.strategy=in-process \
      -PreactNativeArchitectures=${ZIRAN_ANDROID_ABIS:-armeabi-v7a,arm64-v8a} :app:assembleRelease
    ;;
esac
