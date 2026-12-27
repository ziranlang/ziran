package org.ziranlang.sensors.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import com.ziran.app.ZxSensors;
import org.json.JSONArray;
import org.json.JSONObject;

public final class Probe extends Instrumentation {
    private static final String DEFAULT = "{\"op\":\"default\",\"type\":1}";
    private static final String STOP = "{\"op\":\"unregister\",\"id\":7}";

    private static String register(int id, int period) {
        return "{\"op\":\"register\",\"type\":1,\"id\":" + id
            + ",\"samplingPeriodUs\":" + period + "}";
    }

    private static void check(boolean valid, String message) {
        if (!valid) {
            throw new AssertionError(message);
        }
    }

    private static void expect(ZxSensors host, String command, Boolean expected)
        throws Exception {
        JSONObject result = new JSONObject(host.dispatch(command));
        if (expected == null) {
            check(!result.getBoolean("ok") && result.has("error"), result.toString());
        } else {
            check(result.getBoolean("ok") && expected.equals(result.get("value")),
                result.toString());
        }
    }

    private static int samples(ZxSensors host, int id, boolean requireAccuracy)
        throws Exception {
        JSONArray events = new JSONArray(host.drain());
        boolean accuracy = false;
        int count = 0;
        long previous = 0;
        for (int i = 0; i < events.length(); ++i) {
            JSONObject event = events.getJSONObject(i);
            check(event.getInt("id") == id && event.getInt("type") == 1,
                event.toString());
            event.getInt("accuracy");
            if (event.getString("kind").equals("accuracy")) {
                accuracy = true;
                continue;
            }
            check(event.getString("kind").equals("sample"), event.toString());
            long timestamp = event.getLong("timestamp");
            long age = SystemClock.elapsedRealtimeNanos() - timestamp;
            check(timestamp > previous && age >= 0 && age < 15000000000L,
                event.toString());
            previous = timestamp;
            JSONArray values = event.getJSONArray("values");
            check(values.length() == 3, event.toString());
            double norm = 0;
            for (int axis = 0; axis < 3; ++axis) {
                double value = values.getDouble(axis);
                norm += value * value;
            }
            check(norm > 0 && norm < 10000, event.toString());
            count++;
        }
        check(!requireAccuracy || accuracy, "Missing accuracy callback");
        check(count >= 2, "Samples: " + count);
        return count;
    }

    @Override
    public void onCreate(Bundle args) {
        super.onCreate(args);
        start();
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        String start = register(7, 200000);
        try (ZxSensors sleep = new ZxSensors(getTargetContext());
            ZxSensors other = new ZxSensors(getTargetContext())) {
            expect(sleep, DEFAULT, true);
            expect(sleep, DEFAULT.replace("1", "99"), false);
            expect(sleep, register(0, 200000), null);
            expect(sleep, register(7, -1), null);
            expect(sleep, start.replace("200000", "\"200000\""), null);
            expect(sleep, start, true);
            expect(sleep, start, null);
            SystemClock.sleep(1800);
            result.putInt("trackerSamples", samples(sleep, 7, true));
            expect(other, start, true);
            expect(sleep, register(8, 10000), true);
            SystemClock.sleep(4000);
            expect(sleep, STOP, true);
            result.putInt("boundedSamples", samples(sleep, 8, false));
            check(result.getInt("boundedSamples") == 128,
                "Queue did not saturate at 128");
            samples(other, 7, false);
            sleep.close();
            expect(sleep, start, null);
            SystemClock.sleep(1000);
            samples(other, 7, false);
            check(sleep.drain().equals("[]"), "Events after close");
            expect(other, STOP, true);
            SystemClock.sleep(500);
            check(other.drain().equals("[]"), "Events after unregister");
            expect(other, start, true);
            SystemClock.sleep(1000);
            samples(other, 7, false);
        } catch (Throwable failure) {
            result.putString("failure", Log.getStackTraceString(failure));
            finish(Activity.RESULT_CANCELED, result);
            return;
        }
        result.putString("sensors", "PASS");
        finish(Activity.RESULT_OK, result);
    }
}
