#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
export ZIRAN_ROOT=$PWD ZIRAN_DISTRIBUTION=direct ZIRAN_ANDROID_EDITION=standard
compiler=${BUILD_DIR:-build}/ziran-compile
app=org.ziranlang.services.test
driver=org.ziranlang.servicedriver.test
work=$(mktemp -d)
image=$PWD/build/zx-services-$$.zx
moto=(adb -s ZE2223BQZT)
installed=()
cleanup() {
    rm -rf "$work" "$image"
    for package in "${installed[@]}"; do "${moto[@]}" uninstall "$package"; done
}
trap cleanup EXIT
export ZIRAN_ANDROID_MANIFEST=$work/AndroidManifest.xml
cat > "$ZIRAN_ANDROID_MANIFEST" <<XML
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$app">
    <uses-sdk android:minSdkVersion="26" android:targetSdkVersion="36" />
    <uses-permission android:name="android.permission.FOREGROUND_SERVICE" />
    <application android:debuggable="true" android:allowBackup="false">
        <service android:name=".First" android:exported="false" />
        <service android:name="Second" android:exported="false" />
    </application>
</manifest>
XML
export ZIRAN_ANDROID_ZX_SERVICES=$app.First,$app.Second
reject() {
    if python3 -B android/receivers.py "$compiler" "$image" "$work/reject.xml" "$work" '' '' "$1" > "$work/log" 2>&1; then
        echo "unexpected acceptance of $1" >&2; exit 1
    fi
    grep -F "$2" "$work/log"
    test ! -e "$work/services.java"
}
sed 's/exported="false"/exported="true"/' "$ZIRAN_ANDROID_MANIFEST" > "$work/reject.xml"
reject "$app.First" 'private manifest service'
sed 's/android:exported="false"//' "$ZIRAN_ANDROID_MANIFEST" > "$work/reject.xml"
reject "$app.First" 'private manifest service'
cat "$ZIRAN_ANDROID_MANIFEST" > "$work/reject.xml"
reject "$app.Unknown" 'private manifest service'
reject '.First' 'Invalid ZX'
reject "$app.First,$app.First" 'Duplicate ZX'
echo 'export function AndroidStartedService(): boolean { return true; }' > "$work/bad.ts"
"$compiler" source "$work/bad.ts" -o "$image"
reject "$app.First" 'require AndroidStartedService with type'
cat > "$work/handler.ts" <<'TS'
export function main(): void { console.log("ZX started service process"); }
let starts = 0;
let frames = 0;
let destroyed = 0;
export function AndroidStartedService(request: string): string {
    const event = JSON.parse(request);
    const first = event.component === "org.ziranlang.services.test.First";
    if (!first && event.component !== "org.ziranlang.services.test.Second") return "error";
    if (event.flags !== 0) return "error";
    if (event.op === "start") {
        const intent = event.intent;
        starts++;
        if (intent.component.className !== event.component || intent.action !== "FIRE" ||
            intent.extras.id.type !== "long" || intent.extras.id.value !== "9223372036854775807" ||
            event.startId !== (first ? starts : 1)) return "error";
        frames = 2;
        return "2";
    }
    if (event.intent !== null || event.startId !== 0) return "error";
    if (event.op === "create") return "ready";
    if (event.op !== "destroy" || frames !== 0 || starts !== 3) return "error";
    destroyed++;
    if (destroyed === 2) console.log("ZX started services complete");
    return "done";
}
export function AndroidStartedServiceFrame(): boolean {
    if (frames > 0) frames--;
    return frames > 0;
}
TS
"$compiler" source "$work/handler.ts" -o "$image"
python3 -B android/receivers.py "$compiler" "$image" "$ZIRAN_ANDROID_MANIFEST" "$work" '' '' "$ZIRAN_ANDROID_ZX_SERVICES"
test "$(wc -l < "$work/services.java")" -eq 2
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
jar=$sdk/platforms/android-36/android.jar
javac -J-Xmx256m --release 11 -classpath "$jar" -d "$work/classes" android/java/com/ziran/app/*.java @"$work/services.java"
cat > "$work/Probe.java" <<'JAVA'
package org.ziranlang.servicedriver.test;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.Instrumentation;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.PendingIntent;
import android.app.NotificationManager;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.SystemClock;
import android.service.notification.StatusBarNotification;
import com.ziran.app.ZxService;
import com.ziran.app.ZxNotifications;
import java.util.function.Function;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

public final class Probe extends Instrumentation {
    @Override public void onCreate(Bundle args) { start(); }

    @SuppressWarnings("deprecation") // Android 9 reports the calling app's own services.
    private static boolean isForeground(Context app, String component) {
        ActivityManager manager = app.getSystemService(ActivityManager.class);
        for (ActivityManager.RunningServiceInfo info : manager.getRunningServices(Integer.MAX_VALUE)) {
            if (info.service.getClassName().equals(component)) return info.foreground;
        }
        throw new AssertionError("service not running: " + component);
    }

    private static Notification await(NotificationManager manager, String tag, boolean present) {
        long deadline = SystemClock.elapsedRealtime() + 5000;
        do {
            Notification found = null;
            for (StatusBarNotification entry : manager.getActiveNotifications()) {
                if (entry.getId() == 42 && java.util.Objects.equals(tag, entry.getTag())) {
                    found = entry.getNotification();
                }
            }
            if ((found != null) == present) return found;
            SystemClock.sleep(50);
        } while (SystemClock.elapsedRealtime() < deadline);
        throw new AssertionError("notification tag=" + tag + " expected present=" + present);
    }

    private static void reject(Context app, JSONObject request) {
        try {
            ZxNotifications.dispatch(app, request, token -> null);
            throw new AssertionError("accepted " + request);
        } catch (JSONException expected) {}
    }

    private static void notifications(Context app, String first, String second) throws JSONException {
        NotificationManager manager = app.getSystemService(NotificationManager.class);
        ZxNotifications.dispatch(app, new JSONObject().put("op", "channel").put("channel", "probe")
            .put("name", "ZX service test").put("importance", NotificationManager.IMPORTANCE_LOW)
            .put("silent", true), null);
        NotificationChannel channel = manager.getNotificationChannel("probe");
        if (!"ZX service test".contentEquals(channel.getName()) || channel.getSound() != null
                || channel.shouldVibrate() || channel.getImportance() != NotificationManager.IMPORTANCE_LOW)
            throw new AssertionError("wrong channel: " + channel);

        int icon = android.R.drawable.ic_lock_idle_alarm;
        JSONObject minimal = new JSONObject().put("channel", "probe").put("icon", icon);
        JSONObject promote = new JSONObject().put("op", "foreground").put("id", 42)
            .put("component", first).put("notice", minimal);
        if (android.os.Build.VERSION.SDK_INT < 29) reject(app, promote.put("types", 1));
        promote.remove("types");
        if (isForeground(app, first)) throw new AssertionError("already foreground");
        ZxNotifications.dispatch(app, promote, null);
        if (!isForeground(app, first) || isForeground(app, second))
            throw new AssertionError("expected only First to enter the foreground");
        Notification service = await(manager, null, true);
        if ((service.flags & Notification.FLAG_FOREGROUND_SERVICE) == 0 || service.when == 0
                || service.visibility != Notification.VISIBILITY_PRIVATE || service.getTimeoutAfter() != 0)
            throw new AssertionError("wrong service defaults: " + service);

        PendingIntent[] intents = new PendingIntent[3];
        for (int i = 0; i < intents.length; i++) {
            intents[i] = PendingIntent.getBroadcast(app, i, new Intent("WAKE").setPackage(app.getPackageName()),
                PendingIntent.FLAG_IMMUTABLE);
        }
        Function<String, PendingIntent> resolve = token -> {
            switch (token) {
            case "open #1": return intents[0];
            case "wake://2": return intents[1];
            case "dismiss:3": return intents[2];
            default: throw new AssertionError(token);
            }
        };
        long when = System.currentTimeMillis() + 60000;
        JSONObject notice = new JSONObject(minimal.toString()).put("title", "Wake check").put("text", "Awake?")
            .put("category", "alarm").put("ongoing", true).put("visibility", Notification.VISIBILITY_PUBLIC)
            .put("onlyAlertOnce", true).put("content", "open #1").put("fullScreen", "wake://2")
            .put("highPriority", true).put("timeout", 60000).put("when", when).put("chronometer", true)
            .put("countDown", true).put("actions", new JSONArray().put(new JSONObject()
                .put("title", "Dismiss").put("intent", "dismiss:3").put("icon", icon)));
        JSONObject post = new JSONObject().put("op", "notify").put("tag", "wake").put("id", 42);
        for (Object invalid : new Object[]{"42", 1.5, 4294967296L})
            reject(app, post.put("id", invalid).put("notice", minimal));
        post.put("id", 42);
        reject(app, post.put("notice", minimal.put("ongoing", "false")));
        minimal.remove("ongoing");
        reject(app, post.put("notice", notice)); // unresolved token
        ZxNotifications.dispatch(app, post, resolve);
        Notification n = await(manager, "wake", true);
        int flags = Notification.FLAG_ONGOING_EVENT | Notification.FLAG_ONLY_ALERT_ONCE
            | Notification.FLAG_HIGH_PRIORITY;
        if (!"probe".equals(n.getChannelId()) || n.getSmallIcon().getResId() != icon
                || !"Wake check".equals(n.extras.getString(Notification.EXTRA_TITLE))
                || !"Awake?".equals(n.extras.getString(Notification.EXTRA_TEXT))
                || !"alarm".equals(n.category) || n.visibility != Notification.VISIBILITY_PUBLIC
                || (n.flags & flags) != flags || n.getTimeoutAfter() != 60000 || n.when != when
                || !n.extras.getBoolean(Notification.EXTRA_SHOW_CHRONOMETER)
                || !n.extras.getBoolean(Notification.EXTRA_CHRONOMETER_COUNT_DOWN)
                || !intents[0].equals(n.contentIntent) || !intents[1].equals(n.fullScreenIntent)
                || n.actions.length != 1 || !"Dismiss".contentEquals(n.actions[0].title)
                || n.actions[0].getIcon() == null || n.actions[0].getIcon().getResId() != icon
                || !intents[2].equals(n.actions[0].actionIntent))
            throw new AssertionError("wrong wake check: " + n + " " + n.extras);
        ZxNotifications.dispatch(app, new JSONObject().put("op", "cancelNotification")
            .put("tag", "wake").put("id", 42), null);
        await(manager, "wake", false);
        await(manager, null, true);
    }

    @Override public void onStart() {
        Context app = getTargetContext();
        String first = app.getPackageName() + ".First";
        String second = app.getPackageName() + ".Second";
        for (String name : new String[]{first, first, second}) {
            Intent intent = new Intent("FIRE").setClassName(app, name).putExtra("id", Long.MAX_VALUE);
            if (app.startService(intent) == null) throw new AssertionError(name);
        }
        waitForIdleSync();
        SystemClock.sleep(1500);
        try {
            notifications(app, first, second);
        } catch (JSONException error) {
            throw new AssertionError(error);
        }
        if (ZxService.stop(first, 1, true) || !ZxService.stop(first, 2, true))
            throw new AssertionError("wrong stopSelfResult");
        if (!ZxService.stop(second, -1, false)) throw new AssertionError("missing Second");
        SystemClock.sleep(500);
        waitForIdleSync();
        if (ZxService.foreground(first, 42, new Notification(), -1)
                || ZxService.stop(first, -1, false) || ZxService.stop(second, -1, false))
            throw new AssertionError("destroyed service still registered");
        Bundle result = new Bundle();
        result.putInt("pid", android.os.Process.myPid());
        finish(Activity.RESULT_OK, result);
    }
}
JAVA
javac -J-Xmx256m --release 11 -classpath "$jar:$work/classes" -d "$work" "$work/Probe.java"
echo 'PASS private started service declarations, exports and Java classes'
[[ ${1:-} == --device ]] || exit 0
export ZIRAN_ANDROID_PACKAGE=$app ZIRAN_ANDROID_APK=$work/app.apk
export ZIRAN_ANDROID_ABIS=armeabi-v7a ZIRAN_ANDROID_MIN_SDK=26 ZIRAN_ANDROID_TARGET_SDK=36
sh android/build.sh build "$image"
unzip -p "$ZIRAN_ANDROID_APK" assets/app.zx | cmp - "$image"
cat > "$work/Instrumentation.xml" <<XML
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$driver">
    <uses-sdk android:minSdkVersion="26" android:targetSdkVersion="36" />
    <application android:allowBackup="false" />
    <instrumentation android:name=".Probe" android:targetPackage="$app" />
</manifest>
XML
tools=$sdk/build-tools/35.0.0
cd "$work"
"$tools/d8" --thread-count 1 --min-api 26 --lib "$jar" --classpath classes --output . org/ziranlang/servicedriver/test/Probe.class
"$tools/aapt2" link -I "$jar" --manifest Instrumentation.xml -o probe.apk
zip -q -0 probe.apk classes.dex
"$tools/zipalign" 4 probe.apk aligned.apk
export ANDROID_DEBUG_STORE_PASSWORD=android
"$tools/apksigner" sign --ks "$HOME/.android/debug.keystore" --ks-key-alias androiddebugkey \
    --ks-pass env:ANDROID_DEBUG_STORE_PASSWORD --v4-signing-enabled false --out signed.apk aligned.apk
exec 9>"$HOME/.cache/harmony/moto.lock"
flock -w 600 9
for package in "$app" "$driver"; do
    packages=$("${moto[@]}" shell pm list packages "$package")
    [[ -z $packages ]] || { echo "Refusing to replace $package" >&2; exit 1; }
done
"${moto[@]}" install -t app.apk
installed+=("$app")
"${moto[@]}" install -t signed.apk
installed+=("$driver")
timeout 45 "${moto[@]}" shell am instrument -w -r "$driver/.Probe" | tee result
grep -Fqx 'INSTRUMENTATION_CODE: -1' result
pid=$(sed -n 's/^INSTRUMENTATION_RESULT: pid=//p' result)
"${moto[@]}" logcat -d --pid="$pid" | grep -F 'ZX started services complete'
echo 'PASS two private ZX services, repeated starts, wake checks, tagged cancellation, foreground promotion, async frames, stop and destruction on Moto'
