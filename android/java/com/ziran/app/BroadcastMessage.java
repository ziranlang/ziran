package com.ziran.app;

import android.content.ComponentName;
import android.content.Intent;
import android.os.Bundle;
import java.io.Serializable;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Inverse of the typed extras accepted by the Android broadcasts service. */
public final class BroadcastMessage {
    private BroadcastMessage() {
    }

    // A portable Kotlin class has no JVM class file. Keep its declared identity and
    // constructor arguments across Android parceling without loading classes by name.
    private static final class DataExtra implements Serializable {
        private static final long serialVersionUID = 1L;
        private final String payload;

        DataExtra(JSONObject value) throws JSONException {
            if (!(value.get("className") instanceof String)
                || value.getString("className").isEmpty() || value.length() != 2) {
                throw new IllegalArgumentException("Invalid data class extra");
            }
            JSONArray fields = value.getJSONArray("values");
            for (int i = 0; i < fields.length(); i++) {
                Object field = fields.get(i);
                if (field != JSONObject.NULL && !(field instanceof String)
                    && !(field instanceof Boolean) && !(field instanceof Number)) {
                    throw new IllegalArgumentException("Unsupported data class field");
                }
            }
            payload = value.toString();
        }
    }

    public static void putDataExtra(Intent intent, String key, JSONObject value)
        throws JSONException {
        if (intent.getComponent() == null) {
            throw new IllegalArgumentException("Data class extras require a component");
        }
        intent.putExtra(key, new DataExtra(value));
    }

    public static String encode(Intent intent) throws JSONException {
        return object(intent).toString();
    }

    static JSONObject object(Intent intent) throws JSONException {
        JSONObject message = new JSONObject();
        ComponentName component = intent.getComponent();
        if (component != null) {
            message.put("component",
                new JSONObject()
                    .put("packageName", component.getPackageName())
                    .put("className", component.getClassName()));
        }
        message.put("action", intent.getAction());
        message.put("packageName", intent.getPackage());
        message.put("data", intent.getDataString());
        message.put("flags", intent.getFlags());
        JSONObject extras = new JSONObject();
        Bundle bundle = intent.getExtras();
        if (bundle != null) {
            for (String key : bundle.keySet()) {
                Object value = bundle.get(key);
                String type;
                if (value instanceof DataExtra) {
                    type = "data";
                    value = new JSONObject(((DataExtra) value).payload);
                } else if (value instanceof Long) {
                    type = "long";
                    value = value.toString();
                } else if (value instanceof Integer) {
                    type = "int";
                    value = value.toString();
                } else if (value instanceof Boolean) {
                    type = "boolean";
                } else if (value instanceof String) {
                    type = "string";
                } else {
                    throw new IllegalArgumentException(
                        "Unsupported Android broadcast extra");
                }
                extras.put(key, new JSONObject().put("type", type).put("value", value));
            }
        }
        return message.put("extras", extras);
    }
}
