#!/bin/sh
# Standalone SDK builds have no app lock to index nested ziran/host providers.
set -eu
cd "$(dirname "$0")/../.."
export ZIRAN_ROOT=$PWD
compiler=${BUILD_DIR:-build}/ziran-compile
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cat > "$work/client.ts" <<'TS'
import { service } from 'ziran';
const prefs = service('private-storage');
const radio = service('gatt');
const audio = service('pcm');
const events = service('broadcasts');
const started = service('started-services');
const picker = service('activity-results');
const content = service('content-access');
const jobs = service('background-jobs');
const widgets = service('app-widgets');
const segments = service('sleep-segments');
export function main() {
    console.log(prefs('{}'), radio('{}'), audio('{}'), events('{}'), started('{}'), picker('{}'), content('{}'));
    console.log(jobs('{}'), widgets('{}'), segments('{}'));
}
TS
"$compiler" source "$work/client.ts" -o "$work/client.zx"
"$compiler" services "$work/client.zx" --sdk-from "$PWD" --target android -o "$work"
for entry in gatt/Gatt pcm/Pcm broadcasts/Broadcasts started-services/StartedServices \
    activity-results/ActivityResults content-access/ContentAccess background-jobs/BackgroundJobs \
    app-widgets/AppWidgets sleep-segments/SleepSegments; do
    provider=$PWD/modules/host/${entry%/*}
    grep -Fxq "$provider/native.c" "$work/services.sources"
    grep -Fxq "$provider/java/${entry#*/}.java" "$work/services.java"
done
grep -Fxq "$PWD/modules/private-storage/posix.c" "$work/services.sources"
grep -Fxq android.permission.BLUETOOTH_CONNECT "$work/services.permissions"
grep -Fxq android.permission.RECORD_AUDIO "$work/services.permissions"
grep -Fxq com.google.android.gms.permission.ACTIVITY_RECOGNITION "$work/services.permissions"
grep -Fxq com.google.android.gms:play-services-location:19.0.0 "$work/services.maven"
if grep -q '/host/alarms/' "$work/services.sources"; then exit 1; fi
echo 'PASS SDK private storage, GATT, PCM, broadcasts, started services, pickers, content access, jobs, widgets and sleep segments'

# A service-only application must not export a nonexistent broadcast receiver.
cat > "$work/Solo.kt" <<'KT'
package org.ziranlang.solo
import android.app.Service
import android.content.Intent
class Solo : Service() {
    override fun onBind(intent: Intent?) = null
    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        stopSelf(startId)
        return START_NOT_STICKY
    }
}
fun main() {}
KT
"$compiler" source "$work/Solo.kt" -o "$work/solo.zx"
"$compiler" inspect "$work/solo.zx" | python3 -c '
import json, sys
info = json.load(sys.stdin)
exports = {item["name"] for item in info["modules"][info["root"]]["exports"]}
assert {"AndroidStartedService", "AndroidStartedServiceFrame", "AndroidApplicationService"} <= exports
assert not any(name.startswith("AndroidBroadcast") for name in exports)
assert "started-services" in info["services"]
'
echo 'PASS standalone Kotlin service exports'
