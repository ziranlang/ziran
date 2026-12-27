package com.ziran.app;

import android.content.Context;
import android.os.Build;
import android.os.PowerManager;
import android.os.VibrationEffect;
import android.os.Vibrator;
import java.util.HashMap;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** One instance per runtime. Close it when the runtime stops. */
public final class ZxPower implements AutoCloseable {
    private final Context context;
    private final HashMap<String, PowerManager.WakeLock> locks = new HashMap<>();
    private boolean closed;

    // Android can share the same vibrator token across runtimes in this process.
    private static final Object vibrationGuard = new Object();
    private static Object vibrationOwner;
    private final Object token = new Object();
    private Vibrator vibrator;

    public ZxPower(Context context) {
        this.context = context;
    }

    private static String text(JSONObject request, String key) throws JSONException {
        Object value = request.get(key);
        if (!(value instanceof String) || ((String) value).isEmpty()) {
            throw new JSONException("Expected nonempty " + key);
        }
        return (String) value;
    }

    private static long integer(Object value) throws JSONException {
        if (!(value instanceof Long || value instanceof Integer)) {
            throw new JSONException("Expected integer");
        }
        return ((Number) value).longValue();
    }

    private void acquire(JSONObject request) throws JSONException {
        String id = text(request, "id");
        String tag = text(request, "tag");
        long timeout = integer(request.get("timeoutMs"));
        if (timeout <= 0
            || timeout > Long.MAX_VALUE - android.os.SystemClock.uptimeMillis()) {
            throw new JSONException("Invalid timeoutMs");
        }
        PowerManager.WakeLock lock = locks.get(id);
        if (lock == null || !lock.isHeld()) {
            PowerManager manager = context.getSystemService(PowerManager.class);
            lock = manager.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, tag);
        }
        if (request.has("referenceCounted")
            && !(request.get("referenceCounted") instanceof Boolean)) {
            throw new JSONException("Invalid referenceCounted");
        }
        lock.setReferenceCounted(
            request.has("referenceCounted") && request.getBoolean("referenceCounted"));
        lock.acquire(timeout);
        locks.put(id, lock);
    }

    private void vibrate(JSONObject request) throws JSONException {
        if (Build.VERSION.SDK_INT < 26) {
            throw new UnsupportedOperationException("Waveforms require API 26");
        }
        JSONArray values = request.getJSONArray("timings");
        long repeat = integer(request.get("repeat"));
        if (repeat < -1 || repeat >= values.length()) {
            throw new JSONException("Invalid repeat index");
        }
        long[] timings = new long[values.length()];
        long duration = 0;
        for (int i = 0; i < timings.length; i++) {
            timings[i] = integer(values.get(i));
            if (timings[i] < 0 || timings[i] > Long.MAX_VALUE - duration) {
                throw new JSONException("Invalid vibration timing");
            }
            duration += timings[i];
            if (i == repeat - 1) {
                duration = 0;
            }
        }
        if (duration == 0) {
            throw new JSONException("Empty waveform or repeat interval");
        }
        VibrationEffect effect = VibrationEffect.createWaveform(timings, (int) repeat);
        synchronized (vibrationGuard) {
            vibrator = context.getSystemService(Vibrator.class);
            if (vibrator == null || !vibrator.hasVibrator()) {
                throw new IllegalStateException("No vibrator");
            }
            vibrator.vibrate(effect);
            vibrationOwner = token;
        }
    }

    private void cancel() {
        synchronized (vibrationGuard) {
            if (vibrationOwner == token) {
                vibrator.cancel();
                vibrationOwner = null;
            }
        }
    }

    public synchronized String dispatch(JSONObject request) throws JSONException {
        if (closed) {
            throw new IllegalStateException("Power runtime closed");
        }
        switch (text(request, "op")) {
            case "wakeAcquire":
                acquire(request);
                break;
            case "wakeHeld": {
                PowerManager.WakeLock lock = locks.get(text(request, "id"));
                return "{\"ok\":true,\"held\":" + (lock != null && lock.isHeld()) + "}";
            }
            case "wakeRelease": {
                String id = text(request, "id");
                PowerManager.WakeLock lock = locks.get(id);
                if (lock != null && lock.isHeld()) {
                    lock.release();
                }
                if (lock == null || !lock.isHeld()) {
                    locks.remove(id);
                }
                break;
            }
            case "vibrate":
                vibrate(request);
                break;
            case "cancelVibration":
                cancel();
                break;
            default:
                throw new JSONException("Unknown power operation");
        }
        return "{\"ok\":true}";
    }

    @Override
    public synchronized void close() {
        closed = true;
        try {
            for (PowerManager.WakeLock lock : locks.values()) {
                lock.setReferenceCounted(false);
                if (lock.isHeld()) {
                    lock.release();
                }
            }
            locks.clear();
        } finally {
            cancel();
        }
    }
}
