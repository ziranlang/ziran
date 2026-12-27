package org.ziranlang.receiverdriver;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.AlarmManager;
import android.app.Instrumentation;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.SystemClock;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

public final class Probe extends Instrumentation {
    private String marker;
    private boolean independent;
    private boolean nativeReference;

    @Override
    public void onCreate(Bundle args) {
        marker = args.getString("marker");
        nativeReference = "true".equals(args.getString("native"));
        independent = "true".equals(args.getString("independent"));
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

    private Intent message(String name, String action) {
        Context app = getTargetContext();
        return new Intent(action).setClassName(app, app.getPackageName() + "." + name)
            .putExtra("at", 1777000555000L).putExtra("due", Long.MAX_VALUE).putExtra("id", 9).putExtra("marker", marker);
    }

    private long coldAlarm() throws InterruptedException {
        Context app = getTargetContext();
        AlarmManager alarms = app.getSystemService(AlarmManager.class);
        PendingIntent fire = PendingIntent.getBroadcast(app, 9, message("AlarmReceiver", "FIRE"),
            PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
        long due = SystemClock.elapsedRealtime() + 6000;
        try {
            alarms.setExact(AlarmManager.ELAPSED_REALTIME_WAKEUP, due, fire);
            while (receiverPid() == 0 && SystemClock.elapsedRealtime() < due + 5000)
                Thread.sleep(100);
            long delay = SystemClock.elapsedRealtime() - due;
            if (delay < 0 || receiverPid() <= 0)
                throw new AssertionError("unexpected cold alarm timing " + delay);
            return delay;
        } finally {
            alarms.cancel(fire);
            fire.cancel();
        }
    }

    private void dispatch(Intent intent, CountDownLatch complete) {
        Context app = getTargetContext();
        app.sendOrderedBroadcast(intent, null, new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent delivered) {
                complete.countDown();
            }
        }, null, 0, null, null);
    }

    private long send(String name, String action) throws InterruptedException {
        CountDownLatch complete = new CountDownLatch(1);
        long start = SystemClock.elapsedRealtime();
        dispatch(message(name, action), complete);
        if (!complete.await(10, TimeUnit.SECONDS)) throw new AssertionError("delivery timeout");
        return SystemClock.elapsedRealtime() - start;
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        int code = Activity.RESULT_CANCELED;
        try {
            if (receiverPid() != 0) throw new AssertionError("expected a cold receiver process");
            result.putLong("alarmProcessObservedAfterDueMs", coldAlarm());
            int pid = receiverPid();
            long elapsed = send("AlarmReceiver", "CHECK");
            if (pid <= 0 || elapsed < 500 || elapsed >= 8500)
                throw new AssertionError("pending delivery pid=" + pid + " elapsed=" + elapsed);
            result.putInt("receiverPid", pid);
            result.putLong("pendingMs", elapsed);
            result.putLong("warmMs", send("HueReceiver", null));
            // Android maintains separate ordered queues for foreground and
            // background delivery. Neither callback can finish before both arrive.
            CountDownLatch pair = new CountDownLatch(2);
            long start = SystemClock.elapsedRealtime();
            dispatch(message("AlarmReceiver", "PAIR"), pair);
            dispatch(message("HueReceiver", "PAIR").addFlags(Intent.FLAG_RECEIVER_FOREGROUND), pair);
            if (!pair.await(5, TimeUnit.SECONDS)) throw new AssertionError("overlap timeout");
            long pairMs = SystemClock.elapsedRealtime() - start;
            if (pairMs < 250) throw new AssertionError("overlap completed early");
            result.putLong("pairMs", pairMs);
            if (nativeReference) {
                // The Android framework does not apply the ZX host's deadline.
                // An unfinished native result still owns the background queue.
                CountDownLatch outstanding = new CountDownLatch(1);
                dispatch(message("AlarmReceiver", "EXPIRE"), outstanding);
                if (outstanding.await(8500, TimeUnit.MILLISECONDS))
                    throw new AssertionError("framework released unfinished result early");
                CountDownLatch recovered = new CountDownLatch(1);
                dispatch(message("AlarmReceiver", "RECOVER").addFlags(Intent.FLAG_RECEIVER_FOREGROUND), recovered);
                if (!recovered.await(5, TimeUnit.SECONDS))
                    throw new AssertionError("foreground queue blocked by unfinished result");
                result.putString("nativePending", "PASS");
            } else {
                long expiry = send("AlarmReceiver", "EXPIRE");
                if (expiry < 8500 || expiry >= 10000) throw new AssertionError("deadline " + expiry);
                result.putLong("expiryMs", expiry);
                result.putLong("recoveryMs", send("AlarmReceiver", "RECOVER"));
            }
            if (independent) {
                CountDownLatch slow = new CountDownLatch(1);
                CountDownLatch fast = new CountDownLatch(1);
                dispatch(message("AlarmReceiver", "SLOW"), slow);
                dispatch(message("HueReceiver", "FAST").addFlags(Intent.FLAG_RECEIVER_FOREGROUND), fast);
                if (!fast.await(3, TimeUnit.SECONDS) || slow.getCount() == 0)
                    throw new AssertionError("short handler held by longer delivery");
                if (!slow.await(3, TimeUnit.SECONDS)) throw new AssertionError("slow delivery timeout");
                result.putString("independent", "PASS");
            }
            if (receiverPid() != pid) throw new AssertionError("receiver process restarted");
            code = Activity.RESULT_OK;
        } catch (Throwable error) {
            result.putString("failure", error.toString());
        }
        finish(code, result);
    }
}
