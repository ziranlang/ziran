package org.ziranlang.kotlincontext.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothManager;
import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.SharedPreferences;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.content.res.AssetManager;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.AudioTrack;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.provider.AlarmClock;
import android.util.Log;
import com.ziran.app.BroadcastMessage;
import java.io.File;
import java.io.FileInputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashSet;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicReference;
import org.json.JSONException;
import org.json.JSONObject;

public final class Probe extends Instrumentation {
    private static native void runImage(
        Context app, AssetManager assets, AtomicReference<Activity> window);

    @Override
    public void onCreate(Bundle arguments) {
        start();
    }

    private static void check(boolean ok, String key) {
        if (!ok) {
            throw new AssertionError(key);
        }
    }

    private static void verifyShortcuts(Context app) {
        String[] actions = {AlarmClock.ACTION_SET_ALARM, AlarmClock.ACTION_SHOW_ALARMS,
            "xyz.waozi.sleep.OPEN_DIARY", "xyz.waozi.sleep.OPEN_RELAX"};
        String[] labels = {"New alarm", "Alarms", "Sleep log", "Sleep sounds"};
        ShortcutManager manager = app.getSystemService(ShortcutManager.class);
        int count = Math.min(manager.getMaxShortcutCountPerActivity(), actions.length);
        java.util.List<ShortcutInfo> shortcuts = manager.getDynamicShortcuts();
        check(count > 0 && shortcuts.size() == count, "shortcut count");
        HashSet<Integer> seen = new HashSet<>();
        for (ShortcutInfo item : shortcuts) {
            int rank = item.getRank();
            check(rank >= 0 && rank < count && seen.add(rank), "shortcut rank");
            check(actions[rank].equals(item.getId())
                    && labels[rank].contentEquals(item.getShortLabel()),
                "shortcut label");
            check(actions[rank].equals(item.getIntent().getAction())
                    && new ComponentName(app, probe.Launch.class)
                        .equals(item.getIntent().getComponent()),
                "shortcut target");
        }
    }

    private void verifyActivity(Context app) {
        Activity activity = startActivitySync(new Intent(app, probe.Launch.class)
                .setAction("xyz.waozi.sleep.OPEN_DIARY")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
                .putExtra("alarm", 1777000555000L));
        try {
            runImage(app, app.getAssets(), new AtomicReference<>(activity));
            check(activity.isFinishing(), "Kotlin finish");
            check(((probe.Launch) activity).barsVerified,
                "Kotlin system bar colors and restoration");
            check(((probe.Launch) activity).insetsVerified,
                "renderer system bar padding");
            SharedPreferences state =
                app.getSharedPreferences("activity_probe", Context.MODE_PRIVATE);
            check(
                "xyz.waozi.sleep.OPEN_DIARY".equals(state.getString("action", null)),
                "activity action");
            check(state.getLong("alarm", -1L) == 1777000555000L, "activity alarm");
            check(state.getBoolean("disposed", false), "activity disposal");
        } finally {
            if (!activity.isFinishing())
                runOnMainSync(activity::finish);
        }
    }

    private static void verifyRecording(Context app) throws java.io.IOException {
        File clips = new File(app.getNoBackupFilesDir(), "noise");
        File wave = new File(clips, "2000.wav");
        check(!new File(clips, "2000.part").exists(), "clip finalized");
        ByteBuffer expected = ByteBuffer.allocate(6444).order(ByteOrder.LITTLE_ENDIAN);
        expected.put("RIFF".getBytes(StandardCharsets.US_ASCII)).putInt(6436);
        expected.put("WAVEfmt ".getBytes(StandardCharsets.US_ASCII)).putInt(16);
        expected.putShort((short) 1).putShort((short) 1).putInt(16000).putInt(32000);
        expected.putShort((short) 2).putShort((short) 16);
        expected.put("data".getBytes(StandardCharsets.US_ASCII)).putInt(6400);
        for (int i = 0; i < 800; i++) {
            expected.putShort(Short.MIN_VALUE).putShort(Short.MAX_VALUE);
        }
        // The second frame is silent. ByteBuffer.allocate zeroes the tail.
        try (java.io.BufferedInputStream input =
                 new java.io.BufferedInputStream(new FileInputStream(wave))) {
            for (byte value : expected.array()) {
                check(input.read() == (value & 255), "WAV byte");
            }
            check(input.read() == -1, "WAV length");
        }
    }

    private static void verifyBroadcasts(Context app)
        throws InterruptedException, JSONException {
        Intent explicit = new Intent()
                              .setClassName(app, "xyz.waozi.sleep.HueReceiver")
                              .putExtra("due", Long.MAX_VALUE)
                              .putExtra("at", Long.MIN_VALUE);
        JSONObject alarm = new JSONObject()
                               .put("className", "xyz.waozi.sleep.Wake")
                               .put("values",
                                   new org.json.JSONArray()
                                       .put(7)
                                       .put(1777000555000L)
                                       .put(true)
                                       .put("ñ 🌙"));
        BroadcastMessage.putDataExtra(explicit, "wake", alarm);
        android.os.Parcel parcel = android.os.Parcel.obtain();
        try {
            explicit.writeToParcel(parcel, 0);
            parcel.setDataPosition(0);
            explicit = Intent.CREATOR.createFromParcel(parcel);
            explicit.setExtrasClassLoader(BroadcastMessage.class.getClassLoader());
            check(explicit.getSerializableExtra("wake") != null,
                "parcelled serializable extra");
        } finally {
            parcel.recycle();
        }
        JSONObject wire = new JSONObject(BroadcastMessage.encode(explicit));
        JSONObject wake = wire.getJSONObject("extras").getJSONObject("wake");
        check("data".equals(wake.getString("type"))
                && alarm.toString().equals(wake.getJSONObject("value").toString()),
            "data class values");
        try {
            BroadcastMessage.putDataExtra(new Intent("implicit"), "wake", alarm);
            throw new AssertionError("implicit data extra accepted");
        } catch (IllegalArgumentException expected) {
            // A class in the portable image is only meaningful to that app.
        }
        try {
            BroadcastMessage.putDataExtra(explicit, "bad",
                alarm.put("values", new org.json.JSONArray().put(new JSONObject())));
            throw new AssertionError("arbitrary nested data accepted");
        } catch (IllegalArgumentException expected) {
            // Nested objects require an explicit codec.
        }
        check(!wire.has("action") && !wire.has("packageName"),
            "component-only broadcast");
        JSONObject component = wire.getJSONObject("component");
        check(app.getPackageName().equals(component.getString("packageName"))
                && "xyz.waozi.sleep.HueReceiver".equals(
                    component.getString("className")),
            "source class and installed package");
        JSONObject times = wire.getJSONObject("extras");
        check("9223372036854775807".equals(times.getJSONObject("due").get("value"))
                && "-9223372036854775808".equals(
                    times.getJSONObject("at").get("value")),
            "lossless signed timestamps");
        JSONObject rate =
            new JSONObject(BroadcastMessage.encode(new Intent().putExtra("rate", 1.25)))
                .getJSONObject("extras")
                .getJSONObject("rate");
        check("parcel".equals(rate.getString("type"))
                && "java.lang.Double".equals(rate.getString("className")),
            "other extra types arrive as parcels");
        ArrayBlockingQueue<Intent> received = new ArrayBlockingQueue<>(2);
        BroadcastReceiver receiver = new BroadcastReceiver() {
            @Override
            public void onReceive(Context context, Intent message) {
                received.offer(message);
            }
        };
        String event = "xyz.waozi.sleep.EVENT";
        String types = "org.ziranlang.kotlincontext.TYPES";
        IntentFilter filter = new IntentFilter(event);
        filter.addAction(types);
        if (Build.VERSION.SDK_INT >= 33) {
            app.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            app.registerReceiver(receiver, filter);
        }
        try {
            runImage(app, app.getAssets(), null);
            boolean gotEvent = false;
            boolean gotTypes = false;
            for (int i = 0; i < 2; i++) {
                Intent intent = received.poll(5, TimeUnit.SECONDS);
                check(intent != null, "missing broadcast");
                check(app.getPackageName().equals(intent.getPackage()), "destination");
                if (event.equals(intent.getAction())) {
                    check("ALARM_ALERT_START".equals(intent.getStringExtra("event")),
                        "event");
                    check(intent.getLongExtra("timestamp", -1) == 1777000555000L,
                        "timestamp");
                    gotEvent = true;
                } else if (types.equals(intent.getAction())) {
                    check(intent.getIntExtra("minute", -1) == 360, "int extra");
                    check(
                        intent.getLongExtra("smallLong", -1) == 1L, "small long extra");
                    check(intent.getBooleanExtra("enabled", false), "boolean extra");
                    check("ñ 🌙".equals(intent.getStringExtra("label")),
                        "string extra");
                    JSONObject incoming =
                        new JSONObject(BroadcastMessage.encode(intent));
                    JSONObject extras = incoming.getJSONObject("extras");
                    check(types.equals(incoming.getString("action"))
                            && app.getPackageName().equals(
                                incoming.getString("packageName"))
                            && "int".equals(
                                extras.getJSONObject("minute").getString("type"))
                            && "360".equals(
                                extras.getJSONObject("minute").get("value"))
                            && "long".equals(
                                extras.getJSONObject("smallLong").getString("type"))
                            && "1".equals(
                                extras.getJSONObject("smallLong").get("value"))
                            && Boolean.TRUE.equals(
                                extras.getJSONObject("enabled").get("value"))
                            && "ñ 🌙".equals(
                                extras.getJSONObject("label").get("value")),
                        "incoming broadcast wire values");
                    gotTypes = true;
                }
            }
            check(gotEvent && gotTypes, "both broadcasts");
        } finally {
            app.unregisterReceiver(receiver);
        }
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        int code = Activity.RESULT_CANCELED;
        try {
            Context app = getTargetContext().getApplicationContext();
            check("org.ziranlang.kotlincontext.test".equals(app.getPackageName()),
                "scope");
            SharedPreferences prefs =
                app.getSharedPreferences("settings_probe", Context.MODE_PRIVATE);
            check(prefs.edit().clear().putString("native", "from Android").commit(),
                "seed");
            System.loadLibrary("probe");
            long before = SystemClock.elapsedRealtime();
            verifyBroadcasts(app);
            SharedPreferences radio =
                app.getSharedPreferences("bluetooth_probe", Context.MODE_PRIVATE);
            long elapsed = radio.getLong("elapsed", -1);
            check(before <= elapsed && elapsed <= SystemClock.elapsedRealtime(),
                "elapsed");
            BluetoothManager manager = app.getSystemService(BluetoothManager.class);
            BluetoothAdapter adapter = manager == null ? null : manager.getAdapter();
            String permission = Build.VERSION.SDK_INT >= 31
                ? "android.permission.BLUETOOTH_CONNECT"
                : "android.permission.BLUETOOTH";
            boolean permitted = app.checkSelfPermission(permission)
                == android.content.pm.PackageManager.PERMISSION_GRANTED;
            boolean enabled = permitted && adapter != null && adapter.isEnabled();
            check(radio.getInt("sdk", -1) == Build.VERSION.SDK_INT, "SDK version");
            check(radio.getBoolean("available", adapter == null) == (adapter != null),
                "adapter");
            check(radio.getBoolean("permitted", !permitted) == permitted, "permission");
            check(radio.getBoolean("enabled", !enabled) == enabled, "radio state");
            result.putString("bluetooth", "PASS");
            SharedPreferences dispatch =
                app.getSharedPreferences("dispatch", Context.MODE_PRIVATE);
            check(dispatch.getBoolean("resumed", false), "timer resumed");
            check(dispatch.getBoolean("posted", false), "main dispatcher");
            check(dispatch.getBoolean("timeout", false), "deferred timeout cleanup");
            result.putString("dispatch", "PASS");
            SharedPreferences audio =
                app.getSharedPreferences("audio_probe", Context.MODE_PRIVATE);
            int input = AudioRecord.getMinBufferSize(
                48000, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT);
            int output = AudioTrack.getMinBufferSize(
                48000, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_16BIT);
            check(audio.getInt("input", Integer.MIN_VALUE) == input, "input buffer");
            check(audio.getInt("output", Integer.MIN_VALUE) == output, "output buffer");
            check(audio.getInt("mode", Integer.MIN_VALUE)
                    == app.getSystemService(AudioManager.class).getMode(),
                "audio mode");
            check(audio.getBoolean("cancelled", false), "cancel a stalled PCM write");
            result.putString("audio", "PASS");
            result.putString("broadcasts", "PASS");
            File heart = new File(app.getNoBackupFilesDir(), "heart");
            check(Arrays.equals(heart.list(), new String[] {"42.csv"}), "recordings");
            byte[] rows = "1000,67\n3000,71,resume\n".getBytes(StandardCharsets.UTF_8);
            try (FileInputStream in = new FileInputStream(new File(heart, "42.csv"))) {
                for (byte b : rows)
                    check(in.read() == b, "committed row");
                check(in.read() == -1, "partial row");
            }
            verifyRecording(app);
            result.putString("recordings", "PASS");
            check(!prefs.contains("native"), "clear");
            check("complete".equals(prefs.getString("status", null)), "status");
            check(prefs.getInt("minute", -1) == 360, "minute");
            check(prefs.getLong("since", 0) == 1777000555000L, "since");
            check(prefs.getFloat("Rain", 0) == .75f, "Rain");
            check(new HashSet<>(Arrays.asList("START", "STOP"))
                      .equals(prefs.getStringSet("events", null)),
                "events");
            check(prefs.getBoolean("verified", false), "verified");
            result.putString("preferences", "PASS");
            verifyActivity(app);
            result.putString("activity", "PASS");
            result.putString("bars", "PASS");
            verifyShortcuts(app);
            result.putString("shortcuts", "PASS");
            code = Activity.RESULT_OK;
        } catch (Throwable failure) {
            result.putString("failure", Log.getStackTraceString(failure));
        }
        finish(code, result);
    }
}
