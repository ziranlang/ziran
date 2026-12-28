# Shared steps of the ZX component tests. Source this after setting NAME.
# The app under test and its instrumentation driver are separate packages.
set -euo pipefail
export ZIRAN_ROOT=$PWD ZIRAN_DISTRIBUTION=direct ZIRAN_ANDROID_EDITION=standard
compiler=${BUILD_DIR:-build}/ziran-compile
app=org.ziranlang.$NAME.test
driver=org.ziranlang.${NAME}driver.test
work=$(mktemp -d)
image=$PWD/build/zx-$NAME-$$.zx
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
jar=$sdk/platforms/android-36/android.jar
tools=$sdk/build-tools/35.0.0
clang=$sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/armv7a-linux-androideabi26-clang
moto=(adb -s ZE2223BQZT)
installed=()
probe_cleanup() {
    rm -rf "$work" "$image"
    for package in "${installed[@]}"; do "${moto[@]}" uninstall "$package"; done
}
trap probe_cleanup EXIT
export ZIRAN_ANDROID_MANIFEST=$work/AndroidManifest.xml

# Build the packaged image. ZIRAN_ANDROID_ZX_* select its components.
probe_app() {
    export ZIRAN_ANDROID_PACKAGE=$app ZIRAN_ANDROID_APK=$work/app.apk
    export ZIRAN_ANDROID_ABIS=armeabi-v7a ZIRAN_ANDROID_MIN_SDK=26 ZIRAN_ANDROID_TARGET_SDK=36
    sh android/build.sh build "$image"
    unzip -p "$ZIRAN_ANDROID_APK" assets/app.zx | cmp - "$image"
}

# Install both packages under the phone lock and run Probe. Sets $pid and $work/log.
probe_run() {
    cat > "$work/Instrumentation.xml" <<XML
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$driver">
    <uses-sdk android:minSdkVersion="26" android:targetSdkVersion="36" />
    <application android:allowBackup="false" />
    <instrumentation android:name=".Probe" android:targetPackage="$app" />
</manifest>
XML
    mkdir -p "$work/driver"
    find "$work/probe" -name '*.class' -exec "$tools/d8" --thread-count 1 --min-api 26 --lib "$jar" \
        --classpath "$work/classes" --output "$work/driver" {} +
    "$tools/aapt2" link -I "$jar" --manifest "$work/Instrumentation.xml" -o "$work/driver/probe.apk"
    zip -q -0 -j "$work/driver/probe.apk" "$work/driver/classes.dex"
    "$tools/zipalign" 4 "$work/driver/probe.apk" "$work/driver/aligned.apk"
    export ANDROID_DEBUG_STORE_PASSWORD=android
    "$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
        --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false \
        --out "$work/driver/signed.apk" "$work/driver/aligned.apk"
    exec 9>"$HOME/.cache/harmony/moto.lock"
    flock -w 600 9
    for package in "$app" "$driver"; do
        packages=$("${moto[@]}" shell pm list packages "$package")
        [[ -z $packages ]] || { echo "Refusing to replace $package" >&2; exit 1; }
    done
    "${moto[@]}" install -t "$work/app.apk"
    installed+=("$app")
    "${moto[@]}" install -t "$work/driver/signed.apk"
    installed+=("$driver")
    timeout 90 "${moto[@]}" shell am instrument -w -r "$driver/.Probe" | tr -d '\r' | tee "$work/result"
    grep -Fqx 'INSTRUMENTATION_CODE: -1' "$work/result"
    pid=$(sed -n 's/^INSTRUMENTATION_RESULT: pid=//p' "$work/result")
    "${moto[@]}" logcat -d -v raw --pid="$pid" | tr -d '\r' > "$work/log"
}
