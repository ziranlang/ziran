package org.ziranlang.kotlincontext.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import java.io.File;
import java.io.FileInputStream;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashSet;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;

public final class Probe extends Instrumentation {
    private static native void runImage(Context app, AssetManager assets);

    @Override
    public void onCreate(Bundle arguments) {
        start();
    }

    private static void check(boolean ok, String key) {
        if (!ok) {
            throw new AssertionError(key);
        }
    }

    private static void verifyBroadcasts(Context app) throws InterruptedException {
        ArrayBlockingQueue<Intent> received = new ArrayBlockingQueue<>(2);
        BroadcastReceiver receiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent message) {
                received.offer(message);
            }
        };
        String event = "xyz.waozi.sleep.EVENT";
        String types = "org.ziranlang.kotlincontext.TYPES";
        IntentFilter filter = new IntentFilter(event);
        filter.addAction(types);
        if (Build.VERSION.SDK_INT >= 33) {
            app.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            app.registerReceiver(receiver, filter);
        }
        try {
            runImage(app, app.getAssets());
            boolean gotEvent = false;
            boolean gotTypes = false;
            for (int i = 0; i < 2; i++) {
                Intent intent = received.poll(5, TimeUnit.SECONDS);
                check(intent != null, "missing broadcast");
                check(app.getPackageName().equals(intent.getPackage()), "destination");
                if (event.equals(intent.getAction())) {
                    check("ALARM_ALERT_START".equals(intent.getStringExtra("event")),
                        "event");
                    check(intent.getLongExtra("timestamp", -1) == 1777000555000L,
                        "timestamp");
                    gotEvent = true;
                } else if (types.equals(intent.getAction())) {
                    check(intent.getIntExtra("minute", -1) == 360, "int extra");
                    check(
                        intent.getLongExtra("smallLong", -1) == 1L, "small long extra");
                    check(intent.getBooleanExtra("enabled", false), "boolean extra");
                    check("ñ 🌙".equals(intent.getStringExtra("label")),
                        "string extra");
                    gotTypes = true;
                }
            }
            check(gotEvent && gotTypes, "both broadcasts");
        } finally {
            app.unregisterReceiver(receiver);
        }
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        int code = Activity.RESULT_CANCELED;
        try {
            Context app = getTargetContext().getApplicationContext();
            check("org.ziranlang.kotlincontext.test".equals(app.getPackageName()),
                "scope");
            SharedPreferences prefs =
                app.getSharedPreferences("settings_probe", Context.MODE_PRIVATE);
            check(prefs.edit().clear().putString("native", "from Android").commit(),
                "seed");
            System.loadLibrary("probe");
            verifyBroadcasts(app);
            result.putString("broadcasts", "PASS");
            File heart = new File(app.getNoBackupFilesDir(), "heart");
            check(Arrays.equals(heart.list(), new String[] {"42.csv"}), "recordings");
            byte[] rows = "1000,67\n3000,71,resume\n".getBytes(StandardCharsets.UTF_8);
            try (FileInputStream in = new FileInputStream(new File(heart, "42.csv"))) {
                for (byte b : rows)
                    check(in.read() == b, "committed row");
                check(in.read() == -1, "partial row");
            }
            result.putString("recordings", "PASS");
            check(!prefs.contains("native"), "clear");
            check("complete".equals(prefs.getString("status", null)), "status");
            check(prefs.getInt("minute", -1) == 360, "minute");
            check(prefs.getLong("since", 0) == 1777000555000L, "since");
            check(prefs.getFloat("Rain", 0) == .75f, "Rain");
            check(new HashSet<>(Arrays.asList("START", "STOP"))
                      .equals(prefs.getStringSet("events", null)),
                "events");
            check(prefs.getBoolean("verified", false), "verified");
            result.putString("preferences", "PASS");
            code = Activity.RESULT_OK;
        } catch (Throwable failure) {
            result.putString("failure", Log.getStackTraceString(failure));
        }
        finish(code, result);
    }
}
