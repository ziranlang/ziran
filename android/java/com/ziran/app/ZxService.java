package com.ziran.app;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;
import java.util.HashMap;
import org.json.JSONException;
import org.json.JSONObject;

/** Private started services share the process image and its async queue. */
public abstract class ZxService extends Service {
    // Android lifecycle callbacks and service requests are serialized on the main
    // looper.
    private static final HashMap<String, ZxService> live = new HashMap<>();

    public static boolean stop(String component, int startId, boolean result) {
        return CheckedRuntime.uiCall(() -> {
            ZxService service = live.get(component);
            if (service == null)
                return false;
            if (result)
                return service.stopSelfResult(startId);
            if (startId == -1)
                service.stopSelf();
            else
                service.stopSelf(startId);
            return true;
        });
    }

    public static boolean foreground(
        String component, int id, android.app.Notification notification, int types) {
        return CheckedRuntime.uiCall(() -> {
            ZxService service = live.get(component);
            if (service == null) {
                return false;
            }
            if (types == -1) {
                service.startForeground(id, notification);
            } else if (android.os.Build.VERSION.SDK_INT >= 29) {
                service.startForeground(id, notification, types);
            } else {
                return false;
            }
            return true;
        });
    }

    private String dispatch(String op, Intent intent, int flags, int startId) {
        try {
            JSONObject request =
                new JSONObject()
                    .put("component", getClass().getName())
                    .put("op", op)
                    .put("intent",
                        intent == null ? JSONObject.NULL
                                       : BroadcastMessage.object(intent))
                    .put("flags", flags)
                    .put("startId", startId);
            return CheckedRuntime.startedService(this, request.toString());
        } catch (JSONException error) {
            throw new IllegalArgumentException(
                "Invalid Android service request", error);
        }
    }

    @Override
    public final void onCreate() {
        super.onCreate();
        live.put(getClass().getName(), this);
        try {
            if (!"ready".equals(dispatch("create", null, 0, 0)))
                throw new IllegalStateException("ZX service creation failed");
            CheckedRuntime.scheduleStartedFrame(true);
        } catch (RuntimeException | Error error) {
            live.remove(getClass().getName());
            throw error;
        }
    }

    @Override
    public final int onStartCommand(Intent intent, int flags, int startId) {
        String reply = dispatch("start", intent, flags, startId);
        if (reply == null || !reply.matches("[0-3]"))
            throw new IllegalStateException(
                "Invalid ZX service restart code: " + reply);
        CheckedRuntime.scheduleStartedFrame(true);
        return Integer.parseInt(reply);
    }

    @Override
    public final void onDestroy() {
        try {
            if (!"done".equals(dispatch("destroy", null, 0, 0)))
                throw new IllegalStateException("ZX service destruction failed");
        } finally {
            live.remove(getClass().getName());
            CheckedRuntime.scheduleStartedFrame(!live.isEmpty());
            super.onDestroy();
        }
    }

    @Override
    public final IBinder onBind(Intent intent) {
        return null;
    }
}
