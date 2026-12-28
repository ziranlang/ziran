package org.ziranlang.camerazx.probe;

import android.Manifest;
import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.hardware.Camera;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.TextureView;
import android.view.View;
import android.view.ViewGroup;
import com.ziran.app.CameraBridge;
import com.ziran.app.CameraService;
import java.util.concurrent.atomic.AtomicReference;
import org.json.JSONObject;

@SuppressWarnings("deprecation")
public final class Probe extends Instrumentation {
    private String mode;

    public void onCreate(Bundle args) {
        super.onCreate(args);
        mode = args.getString("mode");
        start();
    }

    private static TextureView texture(View root) {
        if (root instanceof TextureView)
            return (TextureView) root;
        if (root instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) root;
            for (int i = 0; i < group.getChildCount(); i++) {
                TextureView child = texture(group.getChildAt(i));
                if (child != null)
                    return child;
            }
        }
        return null;
    }

    private static void check(boolean ok, String message) {
        if (!ok)
            throw new AssertionError(message);
    }

    private void denied(Activity activity) throws Exception {
        CameraBridge bridge =
            new CameraBridge(activity, new AtomicReference<>(activity));
        long token = Long.parseLong(bridge.call("open"));
        try {
            for (int mode : new int[] {1, 3}) {
                runOnMainSync(() -> {
                    View preview = CameraService.create(activity, mode, token);
                    CameraService.release(preview);
                });
                JSONObject event = new JSONObject(bridge.call("poll:" + token));
                check(event.getInt("kind") == 2
                        && event.getString("text").equals("SecurityException"),
                    "Missing permission error");
            }
        } finally {
            bridge.close();
        }
    }

    private void streaming(Activity activity) {
        long[] times = new long[2];
        int[] size = new int[2];
        for (int i = 0; i < 200; i++) {
            runOnMainSync(() -> {
                TextureView v = texture(activity.getWindow().getDecorView());
                if (v == null || !v.isAvailable() || !v.isShown())
                    return;
                // CameraX keeps its texture at the stream size and scales it.
                View frame = (View) v.getParent();
                boolean scaled = frame.getClass().getName().endsWith(".PreviewView");
                View shown = scaled ? frame : v;
                size[0] = shown.getWidth();
                size[1] = shown.getHeight();
                long stamp = v.getSurfaceTexture().getTimestamp();
                if (times[0] == 0)
                    times[0] = stamp;
                times[1] = stamp;
            });
            if (times[1] > times[0] && times[0] > 0) {
                float density = activity.getResources().getDisplayMetrics().density;
                check(size[0] > 0 && Math.abs(size[1] / density - 220) < 2,
                    "Unexpected measured size " + size[0] + "x" + size[1]);
                return;
            }
            SystemClock.sleep(100);
        }
        throw new AssertionError(
            "No live preview " + size[0] + "x" + size[1] + " at " + times[1]);
    }

    private void released(int facing) {
        Camera.CameraInfo info = new Camera.CameraInfo();
        for (int index = 0; index < Camera.getNumberOfCameras(); index++) {
            Camera.getCameraInfo(index, info);
            if (info.facing != facing)
                continue;
            for (int retry = 0; retry < 50; retry++) {
                Camera camera;
                try {
                    camera = Camera.open(index);
                } catch (RuntimeException busy) {
                    SystemClock.sleep(100);
                    continue;
                }
                camera.release();
                return;
            }
        }
        throw new AssertionError("Could not reopen camera after disposal");
    }

    public void onStart() {
        Bundle result = new Bundle();
        try {
            Intent intent =
                new Intent(mode)
                    .setClassName(getTargetContext(), "xyz.waozi.sleep.CameraActivity")
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            Activity activity = startActivitySync(intent);
            boolean granted = activity.checkSelfPermission(Manifest.permission.CAMERA)
                == PackageManager.PERMISSION_GRANTED;
            try {
                if (mode.equals("NFC") || mode.equals("Denied")) {
                    if (mode.equals("NFC"))
                        check(CameraService.nfcStatus(activity) == 0,
                            "Expected missing NFC");
                    else {
                        check(!granted, "Camera already granted");
                        denied(activity);
                    }
                    SystemClock.sleep(1200);
                    AtomicReference<TextureView> found = new AtomicReference<>();
                    runOnMainSync(
                        () -> found.set(texture(activity.getWindow().getDecorView())));
                    check(found.get() == null, "Unexpected camera");
                } else {
                    check(granted, "Missing grant");
                    streaming(activity);
                }
            } finally {
                runOnMainSync(activity::finish);
                for (int i = 0; i < 100 && !activity.isDestroyed(); i++)
                    SystemClock.sleep(50);
                check(activity.isDestroyed(), "Activity still alive");
            }
            if (granted && !mode.equals("NFC"))
                released(mode.equals("Smile") ? Camera.CameraInfo.CAMERA_FACING_FRONT
                                              : Camera.CameraInfo.CAMERA_FACING_BACK);
            result.putString("camera", mode + " PASS");
            finish(Activity.RESULT_OK, result);
        } catch (Throwable failure) {
            result.putString("failure", android.util.Log.getStackTraceString(failure));
            finish(Activity.RESULT_CANCELED, result);
        }
    }
}
