package com.ziran.app;

import android.app.Activity;
import android.content.Context;
import android.content.res.AssetManager;
import android.os.Handler;
import android.os.Looper;
import java.nio.ByteBuffer;
import java.util.concurrent.atomic.AtomicReference;

/** Owns the checked runtime for the process. The Activity only owns its window. */
final class CheckedRuntime {
    static {
        System.loadLibrary("ziran");
    }

    private static final int SERVICE_FRAME_INTERVAL_MS = 250;
    private static final AtomicReference<Activity> window = new AtomicReference<>();
    private static final Handler dispatcher = new Handler(Looper.getMainLooper());
    private static final Runnable serviceFrame = CheckedRuntime::advanceService;
    private static boolean initialized, ownedByProvider;
    private static String pendingService;

    private CheckedRuntime() {
    }

    private static native void nativeInitialize(Context context, AssetManager assets,
        String directory, AtomicReference<Activity> window, ByteBuffer image);
    private static native void nativeDispose();
    private static native String nativeInstalledService(
        String id, String request, boolean updateView);
    private static native boolean nativeServiceFrame(String id);

    private static void initialize(Context context, ByteBuffer image) {
        if (!initialized) {
            Context application = context.getApplicationContext();
            nativeInitialize(application, application.getAssets(),
                application.getFilesDir().getAbsolutePath(), window, image);
            initialized = true;
        }
    }

    static void attach(ZxActivity activity, ByteBuffer image) {
        ZxActivity previous = (ZxActivity) window.get();
        if (previous != null) {
            previous.detachRuntime();
        }
        window.set(activity);
        try {
            initialize(activity, image);
        } catch (RuntimeException error) {
            window.compareAndSet(activity, null);
            throw error;
        }
    }

    static void detach(ZxActivity activity) {
        if (window.compareAndSet(activity, null) && !ownedByProvider) {
            nativeDispose();
            initialized = false;
        }
    }

    static String dispatch(Context context, String id, String request) {
        initialize(context, null);
        boolean operation = !request.equals("api");
        String reply = nativeInstalledService(id, request, operation);
        if (reply != null) {
            ownedByProvider = true;
            if (operation && pendingService == null) {
                pendingService = id;
                dispatcher.post(serviceFrame);
            }
        }
        return reply;
    }

    private static void advanceService() {
        if (nativeServiceFrame(pendingService)) {
            dispatcher.postDelayed(serviceFrame, SERVICE_FRAME_INTERVAL_MS);
        } else {
            pendingService = null;
        }
    }
}
