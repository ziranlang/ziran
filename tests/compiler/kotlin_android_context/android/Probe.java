package org.ziranlang.kotlincontext.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import android.os.Bundle;
import android.util.Log;
import java.util.Arrays;
import java.util.HashSet;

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
            runImage(app, app.getAssets());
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
