package org.ziranlang.power.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.util.Log;
import com.ziran.app.ZxPower;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import org.json.JSONException;
import org.json.JSONObject;

public final class Probe extends Instrumentation {
    @Override
    public void onCreate(Bundle args) {
        super.onCreate(args);
        start();
    }

    private static void check(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static JSONObject call(ZxPower power, String request) throws Exception {
        JSONObject result = new JSONObject(power.dispatch(new JSONObject(request)));
        check(result.getBoolean("ok"), request);
        return result;
    }

    private static void reject(ZxPower power, String request) throws Exception {
        try {
            call(power, request);
            throw new AssertionError("Accepted " + request);
        } catch (JSONException expected) {
            // Invalid input must fail before reaching the device.
        }
    }

    private boolean active(String service, String prefix, String marker)
        throws Exception {
        ParcelFileDescriptor fd =
            getUiAutomation().executeShellCommand("dumpsys " + service);
        try (BufferedReader lines = new BufferedReader(new InputStreamReader(
                 new ParcelFileDescriptor.AutoCloseInputStream(fd)))) {
            boolean found = false;
            boolean valid = false;
            String line;
            while ((line = lines.readLine()) != null) {
                line = line.trim();
                valid |= line.startsWith(
                    service.equals("power") ? "Wake Locks: size=" : prefix);
                found |= line.startsWith(prefix) && line.contains(marker);
            }
            check(valid, "Missing dumpsys output for " + service);
            return found;
        }
    }

    private boolean locked(String tag) throws Exception {
        return active("power", "PARTIAL_WAKE_LOCK", tag);
    }

    private boolean vibrating() throws Exception {
        return active(
            "vibrator", "mCurrentVibration=", getTargetContext().getPackageName());
    }

    private static boolean held(ZxPower power) throws Exception {
        return call(power, "{op:'wakeHeld',id:'a'}").getBoolean("held");
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        try (ZxPower first = new ZxPower(getTargetContext());
            ZxPower second = new ZxPower(getTargetContext())) {
            String acquire = "{op:'wakeAcquire',id:'a',tag:'zx:powerProbe',timeoutMs:";
            String release = "{op:'wakeRelease',id:'a'}";
            String cancel = "{op:'cancelVibration'}";
            reject(first, acquire + "0}");
            reject(first, acquire + "1.5}");
            reject(first, "{op:'vibrate',timings:[5,0],repeat:1}");
            reject(first, "{op:'vibrate',timings:[0,1],repeat:2}");
            call(first, acquire + "600}");
            check(held(first) && !held(second) && locked("zx:powerProbe"),
                "partial lock");
            call(first, acquire + "1500}");
            SystemClock.sleep(750);
            check(held(first), "refresh lost to old timeout");
            long deadline = SystemClock.uptimeMillis() + 3000;
            while (held(first) && SystemClock.uptimeMillis() < deadline) {
                SystemClock.sleep(40);
            }
            check(!held(first) && !locked("zx:powerProbe"), "timeout");
            call(first, release);
            call(first, acquire + "15000}");
            call(first, acquire + "15000}");
            call(second,
                "{op:'wakeAcquire',id:'a',tag:'zx:otherProbe',timeoutMs:15000}");
            call(first, release);
            call(first, release);
            check(!held(first) && !locked("zx:powerProbe") && held(second), "release");
            String counted = acquire + "15000,referenceCounted:true}";
            call(first, counted);
            call(first, counted);
            call(first, release);
            check(held(first) && locked("zx:powerProbe"), "first counted release");
            call(first, release);
            check(!held(first) && !locked("zx:powerProbe"), "last counted release");
            call(first, cancel);
            call(first, "{op:'vibrate',timings:[0,8,5000],repeat:0}");
            call(second, cancel);
            check(vibrating(), "waveform missing after unrelated cancel");
            call(first, cancel);
            check(!vibrating(), "cancel failed");
            call(second, "{op:'vibrate',timings:[5000,1],repeat:-1}");
            first.close();
            check(vibrating() && locked("zx:otherProbe"), "unrelated close");
            second.close();
            check(!vibrating() && !locked("zx:otherProbe"), "close leaked resources");
            try {
                held(second);
                throw new AssertionError("closed runtime accepted request");
            } catch (IllegalStateException expected) {
                result.putString("power", "PASS");
            }
        } catch (Throwable failure) {
            result.putString("failure", Log.getStackTraceString(failure));
            finish(Activity.RESULT_CANCELED, result);
            return;
        }
        finish(Activity.RESULT_OK, result);
    }
}
