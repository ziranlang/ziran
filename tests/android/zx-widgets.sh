#!/bin/bash
# Check ZX app widgets. With --device, bind one through AppWidgetManager on the Moto.
cd "$(dirname "$0")/../.."
NAME=widgets
. tests/android/zx-probe.sh
cat > "$ZIRAN_ANDROID_MANIFEST" <<XML
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="$app">
    <uses-sdk android:minSdkVersion="26" android:targetSdkVersion="36" />
    <application android:debuggable="true" android:allowBackup="false">
        <receiver android:name=".Widget" android:exported="false">
            <intent-filter><action android:name="android.appwidget.action.APPWIDGET_UPDATE" /></intent-filter>
            <meta-data android:name="android.appwidget.provider" android:resource="@xml/sleep_widget" />
        </receiver>
    </application>
</manifest>
XML
export ZIRAN_ANDROID_RES=$work/res ZIRAN_ANDROID_ZX_RECEIVERS=$app.Widget
# Pass the Sleep checkout after --device to bind its real layout and drawables.
if [[ -n ${2:-} ]]; then
    ZIRAN_ANDROID_RES=$(realpath "$2/src/main/res")
    test -f "$ZIRAN_ANDROID_RES/layout/sleep_widget.xml"
else
mkdir -p "$work/res/xml" "$work/res/layout"
cat > "$work/res/xml/sleep_widget.xml" <<'XML'
<appwidget-provider xmlns:android="http://schemas.android.com/apk/res/android" android:minWidth="180dp"
    android:minHeight="72dp" android:initialLayout="@layout/sleep_widget" android:updatePeriodMillis="0" />
XML
cat > "$work/res/layout/sleep_widget.xml" <<'XML'
<LinearLayout xmlns:android="http://schemas.android.com/apk/res/android"
    android:layout_width="match_parent" android:layout_height="match_parent">
    <TextView android:id="@+id/widget_alarm" android:layout_width="wrap_content" android:layout_height="wrap_content" />
    <TextView android:id="@+id/widget_night" android:layout_width="wrap_content" android:layout_height="wrap_content" />
</LinearLayout>
XML
fi
cat > "$work/handler.ts" <<'TS'
import { service } from "ziran";
const widgets = service("app-widgets");
const broadcasts = service("broadcasts");
const self = { packageName: "org.ziranlang.widgets.test", className: "org.ziranlang.widgets.test.Widget" };
const update = "android.appwidget.action.APPWIDGET_UPDATE";
let layout = 0;
let text = 0;
let night = 0;
let delivery = 0;
let waiting = "";
let frames = 0;
export function main(): void {}
function log(line: string): void { console.log("ZXWIDGET " + line); }
function call(request: any): any { return JSON.parse(String(widgets(JSON.stringify(request)))); }
function views(owner: string, intent: string): any {
    return { packageName: owner, layout: layout, actions: [
        { op: "setTextViewText", id: text, text: "Sat · 7:30 ☾" },
        { op: "setTextViewText", id: night, text: "Last sleep · 7h 20m" },
        { op: "setOnClickPendingIntent", id: text, intent: intent },
    ] };
}
function refresh(): void {
    const ids = call({ op: "getAppWidgetIds", component: self }).value;
    const pending = JSON.parse(String(broadcasts(JSON.stringify({ op: "pending", kind: "broadcast", requestCode: "0",
        flags: "67108864", intent: { action: "CLICK", component: self, extras: {
            days: { type: "intList", value: [2, 7] }, codes: { type: "intArray", value: [-1, 9] } } } }))));
    log("foreign views " + call({ op: "updateAppWidget", ids: ids, views: views("com.android.settings", pending.token) }).error);
    log("unknown intent " + call({ op: "updateAppWidget", ids: ids, views: views(self.packageName, "0") }).error);
    log("foreign provider " + call({ op: "getAppWidgetIds", component: { packageName: "other.app", className: "X" } }).error);
    log("updated " + ids.length + " " + call({ op: "updateAppWidget", ids: ids, views: views(self.packageName, pending.token) }).ok);
}
export function AndroidBroadcastService(request: string): string {
    const event = JSON.parse(request);
    const extras = event.extras;
    if (event.action === "SETUP") {
        layout = Number(extras.layout.value);
        text = Number(extras.text.value);
        night = Number(extras.night.value);
        log("extras " + JSON.stringify([extras.days, extras.codes, extras.tone, extras.live.type, extras.live.value,
            extras.live.className, extras.bytes.type, extras.bytes.value.length > 0, extras.none.type]));
        return "done";
    }
    if (event.action === update) {
        log("update " + extras.appWidgetIds.type + " " + extras.appWidgetIds.value.length);
        waiting = String(++delivery);
        frames = 3;
        return "pending:" + waiting;
    }
    log(event.action + " " + JSON.stringify(extras.appWidgetOptions ? extras.appWidgetOptions.className : extras.days || null));
    return "done";
}
export function AndroidBroadcastServiceFrame(): boolean {
    if (frames > 0) {
        frames--;
        if (frames === 0) { refresh(); waiting = ""; }
    }
    return waiting !== "";
}
export function AndroidBroadcastResultService(request: string): string {
    return waiting !== "" && request === "poll:" + waiting ? "pending" : "done";
}
TS
"$compiler" source "$work/handler.ts" -o "$image"
python3 -B android/receivers.py "$compiler" "$image" "$ZIRAN_ANDROID_MANIFEST" "$work" "$app.Widget"
"$clang" -std=c99 -Wall -Werror -Isrc -fsyntax-only modules/host/app-widgets/native.c
javac -J-Xmx256m --release 11 -Xlint:all,-options,-deprecation,-serial -classpath "$jar" -d "$work/classes" \
    android/java/com/ziran/app/*.java @"$work/services.java" \
    modules/host/app-widgets/java/AppWidgets.java modules/host/broadcasts/java/Broadcasts.java
cat > "$work/Probe.java" <<'JAVA'
package org.ziranlang.widgetsdriver.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.appwidget.AppWidgetHost;
import android.appwidget.AppWidgetHostView;
import android.appwidget.AppWidgetManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Binder;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.widget.TextView;
import java.io.ByteArrayOutputStream;
import java.io.FileInputStream;
import java.util.ArrayList;
import java.util.Arrays;

public final class Probe extends Instrumentation {
    @Override public void onCreate(Bundle args) { start(); }

    private AppWidgetHostView view;

    private String shell(String command) throws Exception {
        ParcelFileDescriptor output = getUiAutomation().executeShellCommand(command);
        ByteArrayOutputStream text = new ByteArrayOutputStream();
        try (FileInputStream input = new ParcelFileDescriptor.AutoCloseInputStream(output)) {
            byte[] block = new byte[4096];
            for (int n; (n = input.read(block)) > 0;) text.write(block, 0, n);
        }
        return text.toString("UTF-8");
    }

    private void await(String line) throws Exception {
        long deadline = SystemClock.elapsedRealtime() + 10000;
        String log;
        do {
            log = shell("logcat -d -v raw --pid=" + android.os.Process.myPid());
            if (log.contains("ZXWIDGET " + line)) return;
            SystemClock.sleep(100);
        } while (SystemClock.elapsedRealtime() < deadline);
        throw new AssertionError("missing " + line + "\n" + log);
    }

    private void verify(Context app, int text, int layout) throws Exception {
        ComponentName provider = new ComponentName(app, app.getPackageName() + ".Widget");
        int night = app.getResources().getIdentifier("widget_night", "id", app.getPackageName());
        Bundle live = new Bundle();
        live.putBinder("binder", new Binder());
        app.sendBroadcast(new Intent("SETUP").setComponent(provider)
            .putExtra("layout", layout).putExtra("text", text).putExtra("night", night)
            .putIntegerArrayListExtra("days", new ArrayList<>(Arrays.asList(2, 7)))
            .putExtra("codes", new int[]{Integer.MIN_VALUE, 0}).putExtra("tone", Uri.parse("content://probe/tone"))
            .putExtra("live", live).putExtra("bytes", new ArrayList<>(Arrays.asList(new byte[]{1, 2})))
            .putExtra("none", (String) null));
        await("extras ");
        AppWidgetManager manager = AppWidgetManager.getInstance(app);
        AppWidgetHost host = new AppWidgetHost(app, 7);
        int id = host.allocateAppWidgetId();
        try {
            if (!manager.bindAppWidgetIdIfAllowed(id, provider)) throw new AssertionError("bind refused");
            runOnMainSync(() -> {
                host.startListening();
                view = host.createView(app, id, manager.getAppWidgetInfo(id));
            });
            await("updated 1 true");
            String[] shown = {"", ""};
            for (int i = 0; i < 100 && shown[0].isEmpty(); i++) {
                runOnMainSync(() -> {
                    TextView label = view.findViewById(text);
                    TextView status = view.findViewById(night);
                    if (status != null) shown[1] = status.getText().toString();
                    if (label != null) shown[0] = label.getText().toString();
                });
                SystemClock.sleep(50);
            }
            if (!shown[0].equals("Sat · 7:30 ☾")) throw new AssertionError("shown " + shown[0]);
            if (!shown[1].equals("Last sleep · 7h 20m")) throw new AssertionError("shown " + shown[1]);
            runOnMainSync(() -> view.findViewById(text).performClick());
            await("CLICK ");
            Bundle options = new Bundle();
            options.putInt(AppWidgetManager.OPTION_APPWIDGET_MIN_WIDTH, 200);
            manager.updateAppWidgetOptions(id, options);
            await("android.appwidget.action.APPWIDGET_UPDATE_OPTIONS ");
        } finally {
            host.deleteAppWidgetId(id);
            host.deleteHost();
        }
        await("android.appwidget.action.APPWIDGET_DISABLED ");
    }

    @Override public void onStart() {
        Context app = getTargetContext();
        String name = app.getPackageName();
        try {
            shell("appwidget grantbind --package " + name + " --user 0");
            verify(app, app.getResources().getIdentifier("widget_alarm", "id", name),
                app.getResources().getIdentifier("sleep_widget", "layout", name));
        } catch (Exception error) {
            throw new AssertionError(error);
        }
        Bundle result = new Bundle();
        result.putInt("pid", android.os.Process.myPid());
        finish(Activity.RESULT_OK, result);
    }
}
JAVA
javac -J-Xmx256m --release 11 -encoding UTF-8 -classpath "$jar:$work/classes" -d "$work/probe" "$work/Probe.java"
echo 'PASS app widget receiver, host and Java classes'
[[ ${1:-} == --device ]] || exit 0
probe_app
probe_run
sed -n 's/^.*ZXWIDGET //p' "$work/log" | tee "$work/events" | sort > "$work/sorted"
sort <<'EVENTS' | diff - "$work/sorted"
extras [{"type":"intList","value":[2,7]},{"type":"intArray","value":[-2147483648,0]},{"type":"uri","value":"content://probe/tone"},"parcel",null,"android.os.Bundle","parcel",true,"parcel"]
android.appwidget.action.APPWIDGET_ENABLED null
update intArray 1
foreign views IllegalArgumentException
unknown intent IllegalArgumentException
foreign provider IllegalArgumentException
updated 1 true
CLICK {"type":"intList","value":[2,7]}
android.appwidget.action.APPWIDGET_UPDATE_OPTIONS "android.os.Bundle"
android.appwidget.action.APPWIDGET_DELETED null
android.appwidget.action.APPWIDGET_DISABLED null
EVENTS
echo 'PASS bound, asynchronously updated, clicked, resized and deleted ZX widget on Moto'
