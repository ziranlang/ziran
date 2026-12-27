package com.ziran.app;

import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import java.util.ArrayDeque;
import java.util.HashMap;
import java.util.Map;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Accelerometer subscriptions owned by one runtime. */
public final class ZxSensors implements AutoCloseable {
    private static final int CAPACITY = 128;
    private final SensorManager manager;
    private final Map<Integer, Listener> listeners = new HashMap<>();
    private boolean closed;

    public ZxSensors(Context context) {
        manager = context.getApplicationContext().getSystemService(SensorManager.class);
    }

    private final class Listener implements SensorEventListener {
        final int id;
        final ArrayDeque<JSONObject> pending = new ArrayDeque<>();

        Listener(int id) {
            this.id = id;
        }

        private void enqueue(int accuracy, SensorEvent sample) {
            synchronized (ZxSensors.this) {
                // Android can deliver an old callback after the runtime reuses an ID.
                if (listeners.get(id) != this) {
                    return;
                }
                try {
                    JSONObject event =
                        new JSONObject()
                            .put("id", id)
                            .put("type", Sensor.TYPE_ACCELEROMETER)
                            .put("accuracy", accuracy)
                            .put("kind", sample == null ? "accuracy" : "sample");
                    if (sample != null) {
                        // SensorManager recycles the event and its values after this
                        // call.
                        JSONArray values = new JSONArray();
                        for (int i = 0; i < 3; ++i) {
                            values.put(sample.values[i]);
                        }
                        event.put("timestamp", sample.timestamp).put("values", values);
                    }
                    if (pending.size() == CAPACITY) {
                        pending.removeFirst();
                    }
                    pending.addLast(event);
                } catch (JSONException invalidReading) {
                    // Non-finite sensor readings cannot be represented in JSON.
                    return;
                }
            }
        }

        @Override
        public void onSensorChanged(SensorEvent event) {
            enqueue(event.accuracy, event);
        }

        @Override
        public void onAccuracyChanged(Sensor sensor, int accuracy) {
            enqueue(accuracy, null);
        }
    }

    private static int integer(JSONObject command, String key) throws JSONException {
        Object value = command.get(key);
        if (!(value instanceof Integer)) {
            throw new JSONException("Invalid integer " + key);
        }
        return (Integer) value;
    }

    private boolean execute(JSONObject command) throws JSONException {
        String op = command.getString("op");
        if (op.equals("default")) {
            return integer(command, "type") == Sensor.TYPE_ACCELEROMETER
                && manager.getDefaultSensor(Sensor.TYPE_ACCELEROMETER) != null;
        }
        int id = integer(command, "id");
        if (id <= 0) {
            throw new IllegalArgumentException("Invalid listener ID");
        }
        if (op.equals("unregister")) {
            Listener listener = listeners.get(id);
            if (listener != null) {
                manager.unregisterListener(listener);
                listeners.remove(id);
            }
            return true;
        }
        if (!op.equals("register")) {
            throw new IllegalArgumentException("Unknown sensor operation");
        }
        int period = integer(command, "samplingPeriodUs");
        if (period < 0 || listeners.containsKey(id)) {
            throw new IllegalArgumentException(
                "Invalid sampling period or duplicate listener ID");
        }
        if (integer(command, "type") != Sensor.TYPE_ACCELEROMETER) {
            return false;
        }
        Sensor sensor = manager.getDefaultSensor(Sensor.TYPE_ACCELEROMETER);
        Listener listener = new Listener(id);
        if (sensor == null || !manager.registerListener(listener, sensor, period)) {
            return false;
        }
        listeners.put(id, listener);
        return true;
    }

    public synchronized String dispatch(String json) {
        try {
            if (closed || manager == null) {
                throw new IllegalStateException("Sensor host closed or unavailable");
            }
            boolean value = execute(new JSONObject(json));
            return new JSONObject().put("ok", true).put("value", value).toString();
        } catch (Exception e) {
            return "{\"ok\":false,\"error\":" + JSONObject.quote(e.toString()) + "}";
        }
    }

    public synchronized String drain() {
        JSONArray result = new JSONArray();
        for (Listener listener : listeners.values()) {
            while (!listener.pending.isEmpty()) {
                result.put(listener.pending.removeFirst());
            }
        }
        return result.toString();
    }

    @Override
    public synchronized void close() {
        closed = true;
        for (Listener listener : listeners.values()) {
            manager.unregisterListener(listener);
        }
        listeners.clear();
    }
}
