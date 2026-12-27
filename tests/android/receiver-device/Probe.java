package org.ziranlang.receiverdriver;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.Instrumentation;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.SystemClock;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

public final class Probe extends Instrumentation {
    private String marker;

    @Override
    public void onCreate(Bundle args) {
        marker = args.getString("marker");
        start();
    }

    private int receiverPid() {
        Context app = getTargetContext();
        ActivityManager manager = app.getSystemService(ActivityManager.class);
        for (ActivityManager.RunningAppProcessInfo process : manager.getRunningAppProcesses()) {
            if ((app.getPackageName() + ":alarms").equals(process.processName))
                return process.pid;
        }
        return 0;
    }

    private long send(String name, String action) throws InterruptedException {
        Context app = getTargetContext();
        Intent intent = new Intent(action).setClassName(app, app.getPackageName() + "." + name)
            .putExtra("due", Long.MAX_VALUE).putExtra("id", 9).putExtra("marker", marker);
        CountDownLatch complete = new CountDownLatch(1);
        long start = SystemClock.elapsedRealtime();
        app.sendOrderedBroadcast(intent, null, new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent delivered) {
                complete.countDown();
            }
        }, null, 0, null, null);
        if (!complete.await(10, TimeUnit.SECONDS)) throw new AssertionError("delivery timeout");
        return SystemClock.elapsedRealtime() - start;
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        int code = Activity.RESULT_CANCELED;
        try {
            if (receiverPid() != 0) throw new AssertionError("expected a cold receiver process");
            long elapsed = send("AlarmReceiver", "FIRE");
            int pid = receiverPid();
            if (pid <= 0 || elapsed < 500 || elapsed >= 8500)
                throw new AssertionError("pending delivery pid=" + pid + " elapsed=" + elapsed);
            result.putInt("receiverPid", pid);
            result.putLong("pendingMs", elapsed);
            result.putLong("warmMs", send("HueReceiver", null));
            if (receiverPid() != pid) throw new AssertionError("receiver process restarted");
            code = Activity.RESULT_OK;
        } catch (Throwable error) {
            result.putString("failure", error.toString());
        }
        finish(code, result);
    }
}
