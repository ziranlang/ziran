package org.ziranlang.camerapreview.test;

import android.Manifest;
import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.nfc.NfcAdapter;
import android.os.Bundle;
import android.os.SystemClock;
import android.os.ParcelFileDescriptor;
import android.util.Log;
import android.view.View;
import android.view.ViewGroup;
import androidx.activity.ComponentActivity;
import com.ziran.app.CameraBridge;
import com.ziran.app.CameraService;
import java.io.InputStream;
import java.util.concurrent.atomic.AtomicReference;
import java.util.concurrent.atomic.AtomicBoolean;
import org.json.JSONObject;

/**
 * Exercises the camera-preview host service on the Moto: NFC status parity,
 * QR and barcode TextureView previews, the ML Kit smile stream, and the
 * create/release contract. Reports one Bundle entry per area.
 */
public final class Probe extends Instrumentation {
    private static final String TAG = "CamProbe";
    private static final String PACKAGE = "org.ziranlang.camerapreview.test";
    private static final String[] KEYS = {"feature", "nfc", "qr", "barcode", "smile", "contract"};
    private static final long OPEN_TIMEOUT_MS = 20000;
    private static final long SMILE_TIMEOUT_MS = 30000;

    private ComponentActivity activity;
    private CameraBridge bridge;
    private String feature;
    private String nfc;
    private String contract;
    private String qr;
    private String barcode;
    private String smile;
    private final AtomicBoolean kicked = new AtomicBoolean();

    @Override
    public void onStart() {
        log("instrumentation onStart");
        kick();
    }

    @Override
    public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        log("instrumentation onCreate");
        kick();
    }

    private void kick() {
        if (!kicked.compareAndSet(false, true)) return;
        new Thread(this::run, "probe").start();
    }

    private void run() {
        log("probe start");
        Bundle results = new Bundle();
        String crash = null;
        try {
            execute();
        } catch (Throwable failure) {
            StringBuilder trace = new StringBuilder();
            while (failure != null && trace.length() < 600) {
                if (trace.length() > 0) trace.append(" <- ");
                trace.append(failure.getClass().getSimpleName()).append(": ")
                    .append(failure.getMessage());
                failure = failure.getCause();
            }
            crash = trace.toString();
        }
        put(results, "feature", feature);
        put(results, "nfc", nfc);
        put(results, "contract", contract);
        put(results, "qr", qr);
        put(results, "barcode", barcode);
        put(results, "smile", smile);
        for (String key : KEYS) {
            if (!results.containsKey(key)) results.putString(key, "FAIL:skipped " + crash);
        }
        boolean pass = true;
        for (String key : KEYS) {
            pass &= "PASS".equals(results.getString(key));
        }
        results.putString("probe", pass ? "PASS" : "FAIL");
        log("probe done pass=" + pass + " feature=" + feature + " nfc=" + nfc
            + " contract=" + contract + " qr=" + qr + " barcode=" + barcode
            + " smile=" + smile + (crash == null ? "" : " crash=" + crash));
        finish(pass ? Activity.RESULT_OK : Activity.RESULT_CANCELED, results);
    }

    private static void put(Bundle results, String key, String value) {
        if (value != null) results.putString(key, value);
    }

    private void execute() throws Exception {
        log("target context");
        Context target = getTargetContext();
        log("starting activity");
        AtomicReference<ComponentActivity> launched = new AtomicReference<>();
        AtomicReference<RuntimeException> startFailure = new AtomicReference<>();
        Thread starter = new Thread(() -> {
            try {
                launched.set((ComponentActivity) startActivitySync(
                    new Intent(target, ComponentActivity.class)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)));
            } catch (RuntimeException failure) {
                startFailure.set(failure);
            }
        });
        starter.start();
        starter.join(30000);
        if (startFailure.get() != null) throw startFailure.get();
        if (launched.get() == null) throw new IllegalStateException("activity start timeout");
        activity = launched.get();
        log("activity created, waiting focus");
        long deadline = SystemClock.uptimeMillis() + 15000;
        while (!activity.hasWindowFocus() && SystemClock.uptimeMillis() < deadline) {
            SystemClock.sleep(100);
        }
        if (!activity.hasWindowFocus()) throw new IllegalStateException("no window focus");
        log("focus");
        grantCamera();
        log("camera granted");
        AtomicReference<Activity> window = new AtomicReference<>(activity);
        bridge = new CameraBridge(target, window);
        log("bridge ready");
        feature = checkFeature();
        nfc = checkNfc();
        contract = checkContract();
        qr = checkScan(1);
        barcode = checkScan(2);
        smile = checkSmile();
        log("all checks done");
    }

    private void grantCamera() throws Exception {
        if (getTargetContext().checkSelfPermission(Manifest.permission.CAMERA)
            == PackageManager.PERMISSION_GRANTED) {
            return;
        }
        try (InputStream in = new ParcelFileDescriptor.AutoCloseInputStream(
            getUiAutomation().executeShellCommand(
                "pm grant " + PACKAGE + " android.permission.CAMERA"))) {
            byte[] buffer = new byte[4096];
            while (in.read(buffer) != -1) {}
        }
        if (getTargetContext().checkSelfPermission(Manifest.permission.CAMERA)
            != PackageManager.PERMISSION_GRANTED) {
            throw new IllegalStateException("camera permission not granted");
        }
    }

    private String checkFeature() {
        log("check feature begin");
        if (!"true".equals(bridge.call("feature:android.hardware.camera"))) {
            return "FAIL:camera feature";
        }
        NfcAdapter adapter = NfcAdapter.getDefaultAdapter(activity);
        boolean present = adapter != null;
        String reported = bridge.call("feature:android.hardware.nfc");
        if (!Boolean.toString(present).equals(reported)) return "FAIL:nfc feature " + reported;
        int status = CameraService.nfcStatus(activity);
        int expected = adapter == null ? 0 : adapter.isEnabled() ? 2 : 1;
        if (status != expected) return "FAIL:nfcStatus " + status + " expected " + expected;
        if (!Integer.toString(status).equals(bridge.call("status"))) return "FAIL:bridge status";
        log("check feature done");
        return "PASS";
    }

    private String checkNfc() throws Exception {
        log("check nfc begin status=" + CameraService.nfcStatus(activity));
        int status = CameraService.nfcStatus(activity);
        if (status == 0) {
            try {
                CameraService.nfc(activity, 0);
                return "FAIL:expected NFC unavailable";
            } catch (UnsupportedOperationException expected) {
                log("check nfc done: unavailable as expected");
                return "PASS";
            }
        }
        long token = Long.parseLong(bridge.call("open"));
        try {
            if (status == 2) {
                if (!"true".equals(bridge.call("nfc:" + token))) return "FAIL:reader mode";
                String bad = drainNfc(token, 1200);
                if (bad != null) return bad;
            }
            return "PASS";
        } finally {
            log("check nfc done");
            bridge.call("close:" + token);
        }
    }

    private String checkContract() {
        log("check contract begin");
        Throwable[] caught = new Throwable[1];
        runOnMainSync(() -> {
            try {
                CameraService.create(activity, 4, 0);
            } catch (IllegalArgumentException expected) {
                caught[0] = expected;
            }
        });
        if (!(caught[0] instanceof IllegalArgumentException)) return "FAIL:mode 4 accepted";
        runOnMainSync(() -> CameraService.release(null));
        runOnMainSync(() -> CameraService.release(new View(activity)));
        log("check contract done");
        return "PASS";
    }

    private String checkScan(int mode) throws Exception {
        String outcome = runScan(mode);
        if (outcome != null && outcome.startsWith("TIMEOUT")) {
            log("scan retry mode=" + mode);
            outcome = runScan(mode);
        }
        if (outcome == null) return "PASS";
        return outcome.startsWith("TIMEOUT") ? "FAIL:" + outcome.substring(8) : outcome;
    }

    private String runScan(int mode) throws Exception {
        log("check scan begin mode=" + mode);
        long token = Long.parseLong(bridge.call("open"));
        log("scan token " + token);
        View[] view = new View[1];
        runOnMainSync(() -> {
            view[0] = CameraService.create(activity, mode, token);
            activity.addContentView(view[0], matchParent());
        });
        try {
            JSONObject event;
            try {
                event = new JSONObject(pollUntil(token, 6, OPEN_TIMEOUT_MS));
            } catch (IllegalStateException timeout) {
                return "TIMEOUT:" + timeout.getMessage();
            }
            JSONObject setup = new JSONObject(event.getString("text"));
            if (event.getInt("count") != 0 || event.getDouble("probability") != -1.0) {
                return "FAIL:ready extras " + event;
            }
            log("scan ready " + setup);
            int index = setup.getInt("index");
            int rotation = setup.getInt("rotation");
            int orientation = setup.getInt("orientation");
            int width = setup.getInt("width");
            int height = setup.getInt("height");
            if (index < 0 || orientation < 0 || orientation > 359) return "FAIL:index " + setup;
            if (rotation < 0 || rotation > 3) return "FAIL:rotation " + setup;
            if (width <= 0 || height <= 0) return "FAIL:size " + setup;
            if (setup.getJSONArray("focusModes").length() < 1
                || setup.getJSONArray("inventory").length() < 1
                || setup.getJSONArray("sizes").length() < 1) {
                return "FAIL:metadata " + setup;
            }
            String bad = drainFrames(token, 2500);
            if (bad != null) return bad;
            log("scan drain ok, releasing");
            runOnMainSync(() -> CameraService.release(view[0]));
            SystemClock.sleep(1500);
            String after = bridge.call("poll:" + token);
            if (!"{}".equals(after)) return "FAIL:post release " + after;
            log("check scan done mode=" + mode);
            return "PASS";
        } finally {
            runOnMainSync(() -> {
                if (view[0] != null) CameraService.release(view[0]);
            });
            bridge.call("close:" + token);
        }
    }

    private String checkSmile() throws Exception {
        log("check smile begin");
        long token = Long.parseLong(bridge.call("open"));
        log("smile token " + token);
        View[] view = new View[1];
        runOnMainSync(() -> {
            view[0] = CameraService.create(activity, 3, token);
            activity.addContentView(view[0], matchParent());
        });
        try {
            JSONObject event = new JSONObject(pollUntil(token, 4, SMILE_TIMEOUT_MS));
            log("smile event " + event);
            int count = event.getInt("count");
            double probability = event.getDouble("probability");
            if (count < 0 || probability < -1 || probability > 1) return "FAIL:event " + event;
            String bad = drainFaces(token, 2000);
            if (bad != null) return bad;
            log("smile drain ok, releasing");
            runOnMainSync(() -> CameraService.release(view[0]));
            SystemClock.sleep(1500);
            String after = bridge.call("poll:" + token);
            if (!"{}".equals(after)) return "FAIL:post release " + after;
            log("check smile done");
            return "PASS";
        } finally {
            runOnMainSync(() -> {
                if (view[0] != null) CameraService.release(view[0]);
            });
            bridge.call("close:" + token);
        }
    }

    private static ViewGroup.LayoutParams matchParent() {
        return new ViewGroup.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
    }

    /** Pops events until the requested kind arrives; failure kinds abort. */
    private String pollUntil(long token, int kind, long timeoutMs) throws Exception {
        long deadline = SystemClock.uptimeMillis() + timeoutMs;
        while (SystemClock.uptimeMillis() < deadline) {
            String event = bridge.call("poll:" + token);
            if (!"{}".equals(event)) {
                log("poll event " + event);
                JSONObject parsed = new JSONObject(event);
                int seen = parsed.getInt("kind");
                if (seen == kind) return event;
                if (seen == 2) throw new IllegalStateException("camera failure " + event);
                if (seen == 3) throw new IllegalStateException("detection failure " + event);
                if (seen == 5) throw new IllegalStateException("missing tag " + event);
            }
            SystemClock.sleep(200);
        }
        throw new IllegalStateException("timeout waiting kind " + kind);
    }

    private String drainFrames(long token, long durationMs) throws Exception {
        long deadline = SystemClock.uptimeMillis() + durationMs;
        while (SystemClock.uptimeMillis() < deadline) {
            String event = bridge.call("poll:" + token);
            if (!"{}".equals(event)) {
                log("drain frame " + event);
                JSONObject parsed = new JSONObject(event);
                int kind = parsed.getInt("kind");
                if (kind == 6) return "FAIL:surface rebuilt " + event;
                if (kind != 1) return "FAIL:kind " + event;
            }
            SystemClock.sleep(250);
        }
        return null;
    }

    private String drainFaces(long token, long durationMs) throws Exception {
        long deadline = SystemClock.uptimeMillis() + durationMs;
        while (SystemClock.uptimeMillis() < deadline) {
            String event = bridge.call("poll:" + token);
            if (!"{}".equals(event)) {
                log("drain face " + event);
                JSONObject parsed = new JSONObject(event);
                if (parsed.getInt("kind") != 4) return "FAIL:kind " + event;
            }
            SystemClock.sleep(250);
        }
        return null;
    }

    private String drainNfc(long token, long durationMs) throws Exception {
        long deadline = SystemClock.uptimeMillis() + durationMs;
        while (SystemClock.uptimeMillis() < deadline) {
            String event = bridge.call("poll:" + token);
            if (!"{}".equals(event)) {
                log("drain nfc " + event);
                JSONObject parsed = new JSONObject(event);
                int kind = parsed.getInt("kind");
                if (kind != 1 && kind != 5) return "FAIL:kind " + event;
            }
            SystemClock.sleep(250);
        }
        return null;
    }

    private static void log(String message) {
        Log.i(TAG, message);
    }
}
