package com.ziran.app;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

/** Private started services share the process image and its async queue. */
public abstract class ZxService extends Service {
    public static boolean stop(String component, int startId, boolean result) {
        return CheckedRuntime.uiCall(() -> {
            Service service = ServiceLifecycle.find(component);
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
            Service service = ServiceLifecycle.find(component);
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

    @Override
    public final void onCreate() {
        super.onCreate();
        ServiceLifecycle.create(this);
    }

    @Override
    public final int onStartCommand(Intent intent, int flags, int startId) {
        String reply =
            ServiceLifecycle.dispatch(this, "start", intent, flags, startId, null);
        if (reply == null || !reply.matches("[0-3]"))
            throw new IllegalStateException(
                "Invalid ZX service restart code: " + reply);
        CheckedRuntime.scheduleStartedFrame(true);
        return Integer.parseInt(reply);
    }

    @Override
    public final void onDestroy() {
        try {
            ServiceLifecycle.destroy(this);
        } finally {
            super.onDestroy();
        }
    }

    @Override
    public final IBinder onBind(Intent intent) {
        return null;
    }
}
