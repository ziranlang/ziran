package com.ziran.app;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.Context;
import android.graphics.drawable.Icon;
import java.math.BigDecimal;
import java.util.function.Function;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Maps ZX notification requests to Android, leaving intent ownership to the caller. */
public final class ZxNotifications {
    private ZxNotifications() {
    }

    // JSONObject's typed getters coerce strings, booleans and fractional numbers.
    private static <T> T field(JSONObject object, String key, Class<T> type)
        throws JSONException {
        Object value = object.get(key);
        if (!type.isInstance(value)) {
            throw new JSONException("Expected " + type.getSimpleName() + " for " + key);
        }
        return type.cast(value);
    }

    private static String required(JSONObject object, String key) throws JSONException {
        String value = field(object, key, String.class);
        if (value.isEmpty()) {
            throw new JSONException("Empty " + key);
        }
        return value;
    }

    private static long number(JSONObject object, String key, long min, long max)
        throws JSONException {
        Number value = field(object, key, Number.class);
        try {
            long result = new BigDecimal(value.toString()).longValueExact();
            if (result >= min && result <= max) {
                return result;
            }
        } catch (ArithmeticException | NumberFormatException invalid) {
            throw new JSONException("Expected integer for " + key);
        }
        throw new JSONException("Out of range: " + key);
    }

    private static PendingIntent intent(JSONObject object, String key,
        Function<String, PendingIntent> resolve) throws JSONException {
        if (resolve == null) {
            throw new JSONException("Missing intent resolver for " + key);
        }
        PendingIntent result = resolve.apply(required(object, key));
        if (result == null) {
            throw new JSONException("Unresolved intent for " + key);
        }
        return result;
    }

    private static Notification build(Context context, JSONObject notice,
        Function<String, PendingIntent> resolve) throws JSONException {
        String channel = required(notice, "channel");
        if (context.getSystemService(NotificationManager.class)
                .getNotificationChannel(channel)
            == null) {
            throw new JSONException("Unknown notification channel " + channel);
        }
        Notification.Builder builder =
            new Notification.Builder(context, channel)
                .setSmallIcon((int) number(notice, "icon", 1, Integer.MAX_VALUE));
        if (notice.has("title")) {
            builder.setContentTitle(field(notice, "title", String.class));
        }
        if (notice.has("text")) {
            builder.setContentText(field(notice, "text", String.class));
        }
        if (notice.has("category")) {
            builder.setCategory(field(notice, "category", String.class));
        }
        if (notice.has("autoCancel")) {
            builder.setAutoCancel(field(notice, "autoCancel", Boolean.class));
        }
        if (notice.has("ongoing")) {
            builder.setOngoing(field(notice, "ongoing", Boolean.class));
        }
        if (notice.has("visibility")) {
            builder.setVisibility((int) number(notice, "visibility",
                Notification.VISIBILITY_SECRET, Notification.VISIBILITY_PUBLIC));
        }
        if (notice.has("onlyAlertOnce")) {
            builder.setOnlyAlertOnce(field(notice, "onlyAlertOnce", Boolean.class));
        }
        if (notice.has("content")) {
            builder.setContentIntent(intent(notice, "content", resolve));
        }
        if (notice.has("fullScreen")) {
            builder.setFullScreenIntent(intent(notice, "fullScreen", resolve),
                notice.has("highPriority")
                    && field(notice, "highPriority", Boolean.class));
        } else if (notice.has("highPriority")) {
            throw new JSONException("highPriority requires fullScreen");
        }
        if (notice.has("timeout")) {
            builder.setTimeoutAfter(number(notice, "timeout", 0, Long.MAX_VALUE));
        }
        if (notice.has("when")) {
            builder.setWhen(number(notice, "when", Long.MIN_VALUE, Long.MAX_VALUE));
        }
        if (notice.has("chronometer")) {
            builder.setUsesChronometer(field(notice, "chronometer", Boolean.class));
        }
        if (notice.has("countDown")) {
            builder.setChronometerCountDown(field(notice, "countDown", Boolean.class));
        }
        if (notice.has("actions")) {
            JSONArray actions = field(notice, "actions", JSONArray.class);
            for (int i = 0; i < actions.length(); i++) {
                JSONObject action = actions.getJSONObject(i);
                Icon icon = action.has("icon")
                    ? Icon.createWithResource(
                          context, (int) number(action, "icon", 1, Integer.MAX_VALUE))
                    : null;
                builder.addAction(new Notification.Action
                        .Builder(icon, required(action, "title"),
                            intent(action, "intent", resolve))
                        .build());
            }
        }
        return builder.build();
    }

    public static void dispatch(Context context, JSONObject message,
        Function<String, PendingIntent> resolve) throws JSONException {
        NotificationManager manager =
            context.getSystemService(NotificationManager.class);
        String op = required(message, "op");
        if (op.equals("channel")) {
            NotificationChannel channel = new NotificationChannel(
                required(message, "channel"), required(message, "name"),
                (int) number(message, "importance", NotificationManager.IMPORTANCE_NONE,
                    NotificationManager.IMPORTANCE_MAX));
            if (field(message, "silent", Boolean.class)) {
                channel.setSound(null, null);
                channel.enableVibration(false);
            }
            manager.createNotificationChannel(channel);
            return;
        }
        int id = (int) number(message, "id", Integer.MIN_VALUE, Integer.MAX_VALUE);
        String tag = message.has("tag") ? field(message, "tag", String.class) : null;
        switch (op) {
            case "cancelNotification":
                manager.cancel(tag, id);
                break;
            case "notify":
                manager.notify(
                    tag, id, build(context, message.getJSONObject("notice"), resolve));
                break;
            case "foreground":
                if (tag != null || id == 0) {
                    throw new JSONException(
                        "Foreground requires an untagged, nonzero id");
                }
                String component = required(message, "component");
                int types = message.has("types")
                    ? (int) number(message, "types", -1, Integer.MAX_VALUE)
                    : -1;
                if (!ZxService.foreground(component, id,
                        build(context, message.getJSONObject("notice"), resolve),
                        types)) {
                    throw new JSONException(
                        "Cannot promote service " + component + " with types " + types);
                }
                break;
            default:
                throw new JSONException("Unknown notification operation: " + op);
        }
    }
}
