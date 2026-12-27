package com.ziran.app;

import android.app.Activity;
import android.content.BroadcastReceiver.PendingResult;
import android.content.Context;
import android.content.res.AssetManager;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import java.nio.ByteBuffer;
import java.util.ArrayList;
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
    private static boolean initialized, ownedByService;
    private static String pendingService;

    private static ZxRuntimeThread runtime;

    private static synchronized ZxRuntimeThread owner() {
        if (runtime == null)
            throw new IllegalStateException("ZX runtime is not running");
        return runtime;
    }

    static <T> T call(java.util.concurrent.Callable<T> command) {
        return owner().call(command);
    }

    /** Waits for COMMAND no longer than MILLIS. It still finishes after that. */
    static void callWithin(Runnable command, long millis) {
        owner().callWithin(command, millis);
    }

    static <T> T uiCall(java.util.concurrent.Callable<T> command) {
        return ZxRuntimeThread.uiCall(command);
    }

    private static long posted;

    static synchronized long post(Runnable command) {
        owner().post(command);
        return ++posted;
    }

    static synchronized long posted() {
        return posted;
    }

    private CheckedRuntime() {
    }

    private static native void runtimeInitialize(Context context, AssetManager assets,
        String directory, AtomicReference<Activity> window, ByteBuffer image);
    private static void nativeInitialize(Context context, AssetManager assets,
        String directory, AtomicReference<Activity> window, ByteBuffer image) {
        // A packaged app loads while Android prepares its window. Later commands
        // wait in the queue. Only an opened image can be refused, by its caller.
        if (image == null) {
            CheckedRuntime.post(
                () -> runtimeInitialize(context, assets, directory, window, null));
            return;
        }
        CheckedRuntime.call(() -> {
            runtimeInitialize(context, assets, directory, window, image);
            return null;
        });
    }
    private static native void runtimeDispose();
    private static void nativeDispose() {
        CheckedRuntime.call(() -> {
            runtimeDispose();
            return null;
        });
    }
    private static native String runtimeInstalledService(
        String id, String request, boolean updateView);
    private static String nativeInstalledService(
        String id, String request, boolean updateView) {
        return CheckedRuntime.call(
            () -> runtimeInstalledService(id, request, updateView));
    }
    // Milliseconds until the next frame, or -1 when this service is idle.
    private static native int runtimeServiceFrame(String id, int interval);

    private static void initialize(Context context, ByteBuffer image) {
        if (!initialized) {
            synchronized (CheckedRuntime.class) {
                if (runtime == null)
                    runtime = new ZxRuntimeThread();
            }
            Context application = context.getApplicationContext();
            nativeInitialize(application, application.getAssets(),
                application.getFilesDir().getAbsolutePath(), window, image);
            initialized = true;
        }
    }

    static void startApplication(Context context, String className) {
        initialize(context, null);
        String reply = nativeInstalledService("android-application", className, false);
        if (!"ready".equals(reply))
            throw new IllegalStateException(
                "ZX application failed to start " + className);
        // The application owns the image even after the last window closes.
        ownedByService = true;
    }

    private static final String STARTED = "android-started";
    private static final Runnable startedFrame = CheckedRuntime::advanceStarted;

    static String startedService(Context context, String request) {
        initialize(context, null);
        String reply = nativeInstalledService(STARTED, request, false);
        ownedByService = true;
        return reply;
    }

    static void scheduleStartedFrame(boolean live) {
        dispatcher.removeCallbacks(startedFrame);
        if (live)
            dispatcher.post(startedFrame);
    }

    private static void advanceStarted() {
        int delay = call(() -> runtimeServiceFrame(STARTED, SERVICE_FRAME_INTERVAL_MS));
        if (delay >= 0)
            dispatcher.postDelayed(startedFrame, delay);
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
        if (window.compareAndSet(activity, null) && !ownedByService) {
            nativeDispose();
            initialized = false;
            ZxRuntimeThread detached;
            synchronized (CheckedRuntime.class) {
                detached = runtime;
                runtime = null;
            }
            detached.close();
        }
    }

    // A receiver can be the first component Android creates. All lifecycle
    // changes and PendingResult ownership stay on the main looper. The image
    // runs on the runtime thread, behind its initialization command.
    private static final String BROADCAST = "android-broadcast";
    private static final String RESULT = "android-broadcast-result";
    private static final ArrayList<Delivery> waiting = new ArrayList<>();
    private static boolean frameScheduled;
    private static final Runnable broadcastFrame = CheckedRuntime::advanceBroadcast;

    private static final class Delivery implements Runnable {
        private PendingResult result;
        private String token;

        Delivery(PendingResult result) {
            this.result = result;
        }

        @Override
        public void run() {
            Log.e("Ziran", "Android broadcast exceeded its execution deadline");
            finish();
            expireToken();
        }

        void expireToken() {
            if (token != null)
                post(() -> runtimeInstalledService(RESULT, "expire:" + token, false));
        }

        void finish() {
            if (result == null)
                return;
            dispatcher.removeCallbacks(this);
            waiting.remove(this);
            result.finish();
            result = null;
        }

        void accepted(String reply) {
            if (reply != null && reply.matches("pending:[0-9]{1,16}"))
                token = reply.substring(8);
            if (result == null) {
                expireToken();
                return;
            }
            if (token != null || "pending".equals(reply)) {
                waiting.add(this);
                if (!frameScheduled) {
                    frameScheduled = true;
                    dispatcher.post(broadcastFrame);
                }
            } else {
                if (!"done".equals(reply))
                    Log.e("Ziran", "Broadcast handler failed");
                finish();
            }
        }
    }

    static void broadcast(Context context, String request, PendingResult result) {
        Delivery delivery = new Delivery(result);
        try {
            initialize(context, null);
            if (request.length() > 1024 * 1024)
                throw new IllegalArgumentException(
                    "Broadcast message exceeds the ZX service limit");
            dispatcher.postDelayed(delivery, 8500);
            post(() -> {
                String reply = runtimeInstalledService(BROADCAST, request, true);
                dispatcher.post(() -> delivery.accepted(reply));
            });
            ownedByService = true;
        } catch (RuntimeException | Error error) {
            delivery.finish();
            throw error;
        }
    }

    private static void advanceBroadcast() {
        if (waiting.isEmpty()) {
            frameScheduled = false;
            return;
        }
        // A completed frame cannot acknowledge requests queued behind it.
        ArrayList<Delivery> batch = new ArrayList<>(waiting);
        post(() -> {
            int delay = runtimeServiceFrame(BROADCAST, SERVICE_FRAME_INTERVAL_MS);
            ArrayList<Delivery> completed = new ArrayList<>();
            for (Delivery delivery : batch) {
                if (delivery.token == null) {
                    if (delay < 0)
                        completed.add(delivery);
                    continue;
                }
                String status =
                    runtimeInstalledService(RESULT, "poll:" + delivery.token, false);
                if ("pending".equals(status) && delay >= 0)
                    continue;
                if (!"done".equals(status))
                    Log.e("Ziran", "Invalid broadcast result state");
                completed.add(delivery);
            }
            dispatcher.post(() -> {
                for (Delivery delivery : completed)
                    delivery.finish();
                frameScheduled = !waiting.isEmpty();
                if (frameScheduled)
                    dispatcher.postDelayed(broadcastFrame, Math.max(0, delay));
            });
        });
    }

    static String dispatch(Context context, String id, String request) {
        initialize(context, null);
        boolean operation = !request.equals("api");
        String reply = nativeInstalledService(id, request, operation);
        if (reply != null) {
            ownedByService = true;
            if (operation && pendingService == null) {
                pendingService = id;
                dispatcher.post(serviceFrame);
            }
        }
        return reply;
    }

    private static void advanceService() {
        int delay =
            call(() -> runtimeServiceFrame(pendingService, SERVICE_FRAME_INTERVAL_MS));
        if (delay >= 0) {
            dispatcher.postDelayed(serviceFrame, delay);
        } else {
            pendingService = null;
        }
    }
}
