#!/bin/bash
# Check ZX job services. With --device, run them through JobScheduler on the Moto.
set -euo pipefail
cd "$(dirname "$0")/../.."
export ZIRAN_ROOT=$PWD ZIRAN_DISTRIBUTION=direct ZIRAN_ANDROID_EDITION=standard
compiler=${BUILD_DIR:-build}/ziran-compile
app=org.ziranlang.jobs.test
driver=org.ziranlang.jobdriver.test
work=$(mktemp -d)
image=$PWD/build/zx-jobs-$$.zx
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
    <uses-permission android:name="android.permission.RECEIVE_BOOT_COMPLETED" />
    <application android:debuggable="true" android:allowBackup="false">
        <receiver android:name=".Control" android:exported="false" />
        <service android:name=".Backup" android:permission="android.permission.BIND_JOB_SERVICE" android:exported="true" />
        <service android:name=".Unprotected" android:exported="true" />
    </application>
</manifest>
XML
export ZIRAN_ANDROID_ZX_JOBS=$app.Backup ZIRAN_ANDROID_ZX_RECEIVERS=$app.Control
generate() {
    python3 -B android/receivers.py "$compiler" "$image" "$1" "$work" "$2" '' "$3" '' "$4"
}
reject() {
    if generate "$work/reject.xml" "$1" "$2" "$3" > "$work/log" 2>&1; then
        echo "unexpected acceptance of $1 $2 $3" >&2; exit 1
    fi
    grep -F "$4" "$work/log"
    test ! -e "$work/services.java"
}
cp "$ZIRAN_ANDROID_MANIFEST" "$work/reject.xml"
reject '' '' "$app.Unprotected" 'BIND_JOB_SERVICE'
reject '' '' "$app.Missing" 'BIND_JOB_SERVICE'
reject '' '' .Backup 'Invalid ZX'
reject '' '' "$app.Backup,$app.Backup" 'Duplicate ZX'
reject '' "$app.Backup" "$app.Backup" 'Duplicate ZX'
sed 's/BIND_JOB_SERVICE" android:exported="true"/BIND_JOB_SERVICE"/' "$ZIRAN_ANDROID_MANIFEST" > "$work/reject.xml"
reject '' '' "$app.Backup" 'explicit android:exported'
cp "$ZIRAN_ANDROID_MANIFEST" "$work/reject.xml"
echo 'export function AndroidStartedService(): boolean { return true; }' > "$work/bad.ts"
"$compiler" source "$work/bad.ts" -o "$image"
reject '' '' "$app.Backup" 'require AndroidStartedService with type'
# Each run takes the next plan: finish later, wait for a stop, finish at once, decline.
cat > "$work/handler.ts" <<'TS'
import { service } from "ziran";
const jobs = service("background-jobs");
const started = service("started-services");
const backup = { packageName: "org.ziranlang.jobs.test", className: "org.ziranlang.jobs.test.Backup" };
let plan = "later";
let live = 0;
let frames = 0;
let token = "";
export function main(): void { console.log("ZXJOB process"); }
function finish(): string {
    return String(started(JSON.stringify({ op: "jobFinished", component: backup.className, token: token, reschedule: false })));
}
export function AndroidBroadcastService(request: string): string {
    const event = JSON.parse(request);
    if (event.action === "PLAN") {
        plan = event.extras.plan.value;
        return "done";
    }
    if (event.action === "FINISH") {
        console.log("ZXJOB late " + finish());
        return "done";
    }
    console.log("ZXJOB reply " + jobs(event.extras.request.value));
    return "done";
}
export function AndroidBroadcastServiceFrame(): boolean { return false; }
export function AndroidStartedService(request: string): string {
    const event = JSON.parse(request);
    if (event.component !== backup.className || event.intent !== null || event.startId !== 0) return "error";
    if (event.op === "create") { live++; console.log("ZXJOB create"); return "ready"; }
    if (event.op === "destroy") { live--; console.log("ZXJOB destroy"); return "done"; }
    if (event.job.jobId !== 7) return "error";
    if (event.op === "stopJob") {
        console.log("ZXJOB stop " + (event.job.token === token));
        return "true";
    }
    if (event.op !== "startJob") return "error";
    token = event.job.token;
    console.log("ZXJOB start " + plan);
    if (plan === "decline") return "false";
    if (plan === "now") console.log("ZXJOB now " + finish());
    if (plan === "later") frames = 3;
    return "true";
}
export function AndroidStartedServiceFrame(): boolean {
    if (frames > 0) {
        frames--;
        if (frames === 0) console.log("ZXJOB finished " + finish() + finish());
    }
    return live > 0;
}
TS
"$compiler" source "$work/handler.ts" -o "$image"
generate "$ZIRAN_ANDROID_MANIFEST" "$app.Control" '' "$app.Backup"
grep -Fx "public final class Backup extends com.ziran.app.ZxJobService {}" \
    "$work/receivers/org/ziranlang/jobs/test/Backup.java"
sdk=${ANDROID_HOME:-$HOME/Android/Sdk}
jar=$sdk/platforms/android-36/android.jar
host=modules/host
"$sdk"/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/armv7a-linux-androideabi26-clang \
    -std=c99 -Wall -Werror -Isrc -fsyntax-only "$host/background-jobs/native.c"
javac -J-Xmx256m --release 11 -Xlint:all,-options,-deprecation,-serial -classpath "$jar" -d "$work/classes" \
    android/java/com/ziran/app/*.java @"$work/services.java" \
    "$host/background-jobs/java/BackgroundJobs.java" "$host/started-services/java/StartedServices.java"
cat > "$work/Probe.java" <<'JAVA'
package org.ziranlang.jobdriver.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.app.job.JobInfo;
import android.app.job.JobScheduler;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import java.io.ByteArrayOutputStream;
import java.io.FileInputStream;
import java.util.regex.Pattern;

public final class Probe extends Instrumentation {
    @Override public void onCreate(Bundle args) { start(); }

    private Context app;

    private String shell(String command) throws Exception {
        ParcelFileDescriptor output = getUiAutomation().executeShellCommand(command);
        ByteArrayOutputStream text = new ByteArrayOutputStream();
        try (FileInputStream input = new ParcelFileDescriptor.AutoCloseInputStream(output)) {
            byte[] block = new byte[4096];
            for (int n; (n = input.read(block)) > 0;) text.write(block, 0, n);
        }
        return text.toString("UTF-8");
    }

    private void send(String action, String key, String value) {
        app.sendBroadcast(new Intent(action).setClassName(app, app.getPackageName() + ".Control")
            .putExtra(key, value));
    }

    private JobInfo pending(boolean present) {
        JobScheduler jobs = app.getSystemService(JobScheduler.class);
        long deadline = SystemClock.elapsedRealtime() + 10000;
        JobInfo job;
        do {
            job = jobs.getPendingJob(7);
            if ((job != null) == present) return job;
            SystemClock.sleep(50);
        } while (SystemClock.elapsedRealtime() < deadline);
        throw new AssertionError("pending=" + job);
    }

    private void await(String expected) throws Exception {
        Pattern pattern = Pattern.compile(expected, Pattern.DOTALL);
        long deadline = SystemClock.elapsedRealtime() + 10000;
        String log;
        do {
            log = shell("logcat -d -v brief --pid=" + android.os.Process.myPid());
            if (pattern.matcher(log).find()) return;
            SystemClock.sleep(100);
        } while (SystemClock.elapsedRealtime() < deadline);
        throw new AssertionError("missing " + expected + "\n" + log);
    }

    private void run(String plan) throws Exception {
        send("PLAN", "plan", plan);
        SystemClock.sleep(300);
        shell("cmd jobscheduler run -f " + app.getPackageName() + " 7");
        if (plan.equals("stop")) {
            await("ZXJOB start stop");
            SystemClock.sleep(500);
            shell("cmd jobscheduler timeout " + app.getPackageName() + " 7");
            await("ZXJOB stop true");
            send("FINISH", "plan", plan);
            await("ZXJOB late ");
        }
        await("ZXJOB start " + plan + ".*ZXJOB destroy");
        pending(true); // A periodic job stays scheduled after every outcome.
    }

    private void schedule(String fields) {
        send("CALL", "request", "{\"op\":\"schedule\",\"job\":{" + fields + "}}");
    }

    private static String component(String owner, String name) {
        return "\"id\":7,\"component\":{\"packageName\":\"" + owner + "\",\"className\":\"" + name + "\"}";
    }

    @Override public void onStart() {
        app = getTargetContext();
        String name = app.getPackageName();
        String backup = component(name, name + ".Backup");
        Bundle result = new Bundle();
        try {
            shell("cmd deviceidle whitelist +" + name);
            schedule(component("com.android.settings", name + ".Backup") + ",\"periodic\":\"86400000\"");
            schedule(component(name, name + ".Missing") + ",\"periodic\":\"86400000\"");
            schedule(component(name, name + ".Unprotected") + ",\"periodic\":\"86400000\"");
            schedule(backup + ",\"idle\":true");
            await("(IllegalArgumentException.*){4}");
            pending(false);
            schedule(backup + ",\"periodic\":\"86400000\",\"persisted\":true");
            JobInfo job = pending(true);
            if (!job.isPeriodic() || !job.isPersisted() || job.getIntervalMillis() != 86400000
                    || !job.getService().getClassName().equals(name + ".Backup"))
                throw new AssertionError("wrong job " + job);
            run("later");
            run("stop");
            run("now");
            run("decline");
            send("CALL", "request", "{\"op\":\"cancel\",\"id\":7}");
            pending(false);
            schedule(backup + ",\"periodic\":\"86400000\",\"persisted\":true");
            pending(true);
        } catch (Exception error) {
            throw new AssertionError(error);
        }
        result.putInt("pid", android.os.Process.myPid());
        finish(Activity.RESULT_OK, result);
    }
}
JAVA
javac -J-Xmx256m --release 11 -classpath "$jar:$work/classes" -d "$work" "$work/Probe.java"
echo 'PASS job service declarations, exports and Java classes'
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
"$tools/d8" --thread-count 1 --min-api 26 --lib "$jar" --classpath classes --output . \
    org/ziranlang/jobdriver/test/*.class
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
timeout 90 "${moto[@]}" shell am instrument -w -r "$driver/.Probe" | tee result
grep -Fqx 'INSTRUMENTATION_CODE: -1' result
pid=$(sed -n 's/^INSTRUMENTATION_RESULT: pid=//p' result | tr -d '\r')
# Android may also run a periodic job by itself, up to the end of the process.
# Compare finished lifecycles.
lifecycles() {
    tr -d '\r' | sed -n 's/^.*ZXJOB \(create\|start\|stop\|now\|finished\|destroy\)/\1/p' |
        sed 's/^destroy$/&;/' | tr '\n' ' ' | tr ';' '\n' | sed 's/^ *//;s/ *$//' | sed '/destroy$/!d' | uniq
}
"${moto[@]}" logcat -d -v raw --pid="$pid" > log
yes='{"ok":true,"value":true}' no='{"ok":true,"value":false}'
grep -F "ZXJOB late $no" log
lifecycles < log | diff - <(cat <<EVENTS
create start later finished $yes$no destroy
create start stop stop true destroy
create start now now $yes destroy
create start decline destroy
EVENTS
)
# JobScheduler starts a dead process for the job. No window or receiver is involved.
since=$("${moto[@]}" shell date "+%m-%d_%H:%M:%S.000" | tr -d '\r' | tr _ ' ')
"${moto[@]}" shell cmd jobscheduler run -f "$app" 7
for ((try = 0; try < 40; try++)); do
    "${moto[@]}" logcat -d -v brief -T "$since" > recent
    grep -F ZXJOB recent | grep -v "( *$pid)" > cold || true
    if grep -Fq 'ZXJOB destroy' cold; then break; fi
    sleep 0.25
done
cat cold
lifecycles < cold | diff - <(echo "create start later finished $yes$no destroy")
echo 'PASS scheduled, finished, stopped, declined and cancelled ZX jobs, and a job in a cold process, on Moto'
