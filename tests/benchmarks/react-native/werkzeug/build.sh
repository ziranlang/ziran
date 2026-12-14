#!/bin/sh
set -eu
src=$(realpath "$(dirname "$0")")
root=$(realpath "$src/../../../..")
werk=$root/apps/waozi/werkzeug
out=$werk/build
export ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}
version=0.88.1
cache=${WERK_REFERENCE_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/ziran/werkzeug-reference}/$version
tool=${1:-calculator}
case "$tool" in
    calculator) label=Calculator; package=org.ziranlang.werkzeug ;;
    taskmgr) label="Task Manager"; package=org.ziranlang.werkzeug.taskmgr; cache=$cache/taskmgr ;;
    clock)
        clock=$root/apps/kryon/clock
        test -f "$clock/src/Clock.tsx" || { echo "Clock comparison requires $clock/src/Clock.tsx" >&2; exit 1; }
        label=Clock; package=org.ziranlang.werkzeug.clock; cache=$cache/clock ;;
    *) echo "Expected calculator, clock or taskmgr" >&2; exit 2 ;;
esac
mkdir -p "$cache" "$out"
cd "$cache"
npm pack "@react-native-community/template@$version" --prefer-offline --silent
tar xzf "react-native-community-template-$version.tgz"
cd package/template
npm install --prefer-offline --no-audit --no-fund --no-package-lock
cp "$src/material.tsx" .
if [ "$tool" = taskmgr ]; then
    task=$root/apps/waozi/taskmgr
    java=android/app/src/main/java
    mkdir -p "$java/com/ziran/modules"
    cp "$src/taskmgr/App.tsx" "$task/src/TaskManager.tsx" "$task/src/model.ts" "$task/src/mobile.ts" .
    cp "$src/taskmgr/TaskPackage.java" "$java/com/helloworld/"
    cp "$task/provider/taskmgr/TaskManager.java" "$java/com/ziran/modules/"
    sed -i 's|// add(MyReactNativePackage())|add(TaskPackage())|' "$java/com/helloworld/MainApplication.kt"
    sed -n '/<uses-permission/,/<\/queries>/p' "$task/packaging/android/AndroidManifest.xml" > "$cache/permissions.xml"
    sed -i "/<manifest /r $cache/permissions.xml" android/app/src/main/AndroidManifest.xml
elif [ "$tool" = clock ]; then
    cp "$src/clock/App.tsx" "$clock/src/Clock.tsx" "$clock/src/stopwatch.ts" "$clock/src/model.ts" "$clock/src/time.ts" "$clock/src/world.ts" "$clock/src/zones.ts" .
else
    cp "$src/App.tsx" "$werk/apps/calculator/Calculator.tsx" "$werk/apps/calculator/arithmetic.ts" .
fi
cat > tsconfig.werkzeug.json <<'JSON'
{
  "extends": "@react-native/typescript-config",
  "compilerOptions": {
    "noEmit": true,
    "paths": { "@mui/material": ["./material.tsx"] }
  },
  "include": ["App.tsx", "material.tsx"]
}
JSON
node_modules/.bin/tsc -p tsconfig.werkzeug.json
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
sed -i 's/applicationId "com.helloworld"/applicationId "'"$package"'.react"/; s|storeFile file(.*)|storeFile file(System.getProperty("user.home") + "/.android/debug.keystore")|' app/build.gradle
sed -i "s/Hello App Display Name/$label RN/" app/src/main/res/values/strings.xml
./gradlew --no-daemon --max-workers=2 -Pkotlin.compiler.execution.strategy=in-process -PreactNativeArchitectures=x86_64,armeabi-v7a :app:assembleRelease
cp app/build/outputs/apk/release/app-release.apk "$out/$tool-react.apk"
cd "$root"
if [ "$tool" = taskmgr ]; then
    manifest=$task/packaging/android/AndroidManifest.xml
    entry=$task/src/android-standalone.tsx
    sed 's/android:label="Task Manager"/android:label="Task Manager ZX"/' "$manifest" > "$cache/AndroidManifest.xml"
else
    entry=$werk/packaging/android/$tool.tsx
    if [ "$tool" = clock ]; then entry=$clock/src/comparison.tsx; fi
    sed 's/android:debuggable="true"/android:debuggable="false"/;s/android:label="Ziran"/android:label="'"$label"' ZX"/' android/ZxManifest.xml > "$cache/AndroidManifest.xml"
fi
ZIRAN_ANDROID_ABIS='x86_64 armeabi-v7a' ZIRAN_ANDROID_MANIFEST="$cache/AndroidManifest.xml" \
 ZIRAN_ANDROID_PACKAGE="$package.zx" ZIRAN_ANDROID_APK="$out/$tool-zx.apk" \
 ./android/build.sh build "$entry"
