package com.ziran.app;

import org.json.JSONException;
import org.json.JSONObject;

/** The JSON reply form and strict request fields of Android host services. */
public final class HostReply {
    private HostReply() {
    }

    public static JSONObject ok() throws JSONException {
        return new JSONObject().put("ok", true);
    }

    /** JSONObject's typed getters coerce strings, booleans and fractional numbers. */
    public static <T> T field(JSONObject object, String key, Class<T> type)
        throws JSONException {
        Object value = object.get(key);
        if (!type.isInstance(value))
            throw new IllegalArgumentException("Invalid " + key);
        return type.cast(value);
    }

    /** Names the public Android exception, with its own message. */
    public static String failure(Exception failure) {
        String error = failure instanceof IllegalStateException
            ? "IllegalStateException"
            : failure instanceof SecurityException ? "SecurityException"
                                                   : "IllegalArgumentException";
        try {
            return new JSONObject()
                .put("ok", false)
                .put("error", error)
                .put("message", failure.getMessage())
                .toString();
        } catch (JSONException impossible) {
            throw new IllegalStateException(impossible);
        }
    }
}
