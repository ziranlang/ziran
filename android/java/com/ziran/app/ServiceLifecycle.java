package com.ziran.app;

import android.app.Service;
import android.content.Intent;
import java.util.HashMap;
import org.json.JSONException;
import org.json.JSONObject;

/** The process's live ZX services, whether started or bound by the job scheduler. */
final class ServiceLifecycle {
    // Android lifecycle callbacks and service requests are serialized on the main
    // looper.
    private static final HashMap<String, Service> live = new HashMap<>();

    private ServiceLifecycle() {
    }

    static Service find(String component) {
        return live.get(component);
    }

    static String dispatch(Service service, String op, Intent intent, int flags,
        int startId, JSONObject job) {
        try {
            JSONObject request =
                new JSONObject()
                    .put("component", service.getClass().getName())
                    .put("op", op)
                    .put("intent",
                        intent == null ? JSONObject.NULL
                                       : BroadcastMessage.object(intent))
                    .put("flags", flags)
                    .put("startId", startId);
            if (job != null)
                request.put("job", job);
            return CheckedRuntime.startedService(service, request.toString());
        } catch (JSONException error) {
            throw new IllegalArgumentException(
                "Invalid Android service request", error);
        }
    }

    static void create(Service service) {
        String name = service.getClass().getName();
        live.put(name, service);
        try {
            if (!"ready".equals(dispatch(service, "create", null, 0, 0, null)))
                throw new IllegalStateException("ZX service creation failed");
            CheckedRuntime.scheduleStartedFrame(true);
        } catch (RuntimeException | Error error) {
            live.remove(name);
            throw error;
        }
    }

    static void destroy(Service service) {
        try {
            if (!"done".equals(dispatch(service, "destroy", null, 0, 0, null)))
                throw new IllegalStateException("ZX service destruction failed");
        } finally {
            live.remove(service.getClass().getName());
            CheckedRuntime.scheduleStartedFrame(!live.isEmpty());
        }
    }
}
