package com.ziran.app;

import android.content.ComponentName;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Parcel;
import android.util.Base64;
import java.io.Serializable;
import java.util.ArrayList;
import java.util.Iterator;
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

    // Nobody may ever read this extra, so it must not stop the delivery. A host
    // service can still decode the original value.
    private static JSONObject parcel(Object value) throws JSONException {
        Object encoded = JSONObject.NULL;
        Parcel parcel = Parcel.obtain();
        try {
            parcel.writeValue(value);
            encoded = Base64.encodeToString(parcel.marshall(), Base64.NO_WRAP);
        } catch (RuntimeException live) {
            // Binders and file descriptors cannot be marshalled.
        } finally {
            parcel.recycle();
        }
        return new JSONObject()
            .put("type", "parcel")
            .put("value", encoded)
            .put("className",
                value == null ? JSONObject.NULL : value.getClass().getName());
    }

    /**
     * An intent with the serializable extras of a delivered one, for system decoders.
     */
    public static Intent serialized(JSONObject extras) throws JSONException {
        Intent intent = new Intent();
        for (Iterator<String> keys = extras.keys(); keys.hasNext();) {
            String key = keys.next();
            JSONObject extra = extras.getJSONObject(key);
            String type = extra.getString("type");
            if (type.equals("intList")) {
                putInts(intent, key, extra.getJSONArray("value"), true);
            } else if (type.equals("parcel") && !extra.isNull("value")) {
                byte[] bytes = Base64.decode(extra.getString("value"), Base64.NO_WRAP);
                Parcel parcel = Parcel.obtain();
                try {
                    parcel.unmarshall(bytes, 0, bytes.length);
                    parcel.setDataPosition(0);
                    Object value =
                        parcel.readValue(BroadcastMessage.class.getClassLoader());
                    if (value instanceof Serializable)
                        intent.putExtra(key, (Serializable) value);
                } finally {
                    parcel.recycle();
                }
            }
        }
        return intent;
    }

    private static boolean integers(ArrayList<?> list) {
        for (Object item : list) {
            if (!(item instanceof Integer))
                return false;
        }
        return true;
    }

    /** The typed form of one Android extra. */
    public static JSONObject extra(Object value) throws JSONException {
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
        } else if (value instanceof Uri) {
            type = "uri";
            value = value.toString();
        } else if (value instanceof int[]) {
            type = "intArray";
            JSONArray items = new JSONArray();
            for (int item : (int[]) value)
                items.put(item);
            value = items;
        } else if (value instanceof ArrayList && integers((ArrayList<?>) value)) {
            type = "intList";
            value = new JSONArray((ArrayList<?>) value);
        } else {
            return parcel(value);
        }
        return new JSONObject().put("type", type).put("value", value);
    }

    @SuppressWarnings("deprecation")
    public static JSONObject extras(Intent intent) throws JSONException {
        JSONObject extras = new JSONObject();
        Bundle bundle = intent.getExtras();
        if (bundle != null) {
            for (String key : bundle.keySet())
                extras.put(key, extra(bundle.get(key)));
        }
        return extras;
    }

    public static void putInts(Intent intent, String key, JSONArray items, boolean list)
        throws JSONException {
        ArrayList<Integer> values = new ArrayList<>();
        for (int i = 0; i < items.length(); i++) {
            if (!(items.get(i) instanceof Integer))
                throw new IllegalArgumentException("Expected integers");
            values.add((Integer) items.get(i));
        }
        if (list) {
            intent.putIntegerArrayListExtra(key, values);
            return;
        }
        int[] array = new int[values.size()];
        for (int i = 0; i < array.length; i++)
            array[i] = values.get(i);
        intent.putExtra(key, array);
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
        return message.put("extras", extras(intent));
    }
}
