package com.ziran.app;

import android.content.ComponentName;
import android.content.Intent;
import android.os.Bundle;
import org.json.JSONException;
import org.json.JSONObject;

/** Inverse of the typed extras accepted by the Android broadcasts service. */
public final class BroadcastMessage {
    private BroadcastMessage() {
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
                if (value instanceof Long) {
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
