package org.ziranlang.mediaplayer.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.Bundle;
import android.os.PowerManager;
import android.os.SystemClock;
import android.util.Log;
import com.ziran.app.ZxMediaPlayer;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import org.json.JSONArray;
import org.json.JSONObject;

public final class Probe extends Instrumentation {
    private ZxMediaPlayer host;

    private static void check(boolean condition, String detail) {
        if (!condition) {
            throw new AssertionError(detail);
        }
    }

    private String fixture(boolean valid) throws Exception {
        File file = new File(
            getTargetContext().getCacheDir(), valid ? "silent.wav" : "bad.wav");
        // Half a second of mono PCM16 at 8 kHz.
        ByteBuffer wav = ByteBuffer.allocate(8044).order(ByteOrder.LITTLE_ENDIAN);
        if (valid) {
            wav.putInt(0x46464952).putInt(8036).putInt(0x45564157).putInt(0x20746d66);
            wav.putInt(16).putShort((short) 1).putShort((short) 1).putInt(8000).putInt(
                16000);
            wav.putShort((short) 2)
                .putShort((short) 16)
                .putInt(0x61746164)
                .putInt(8000);
        }
        try (FileOutputStream stream = new FileOutputStream(file)) {
            stream.write(wav.array());
        }
        return Uri.fromFile(file).toString();
    }

    private JSONObject call(int id, String op, Object... fields) throws Exception {
        JSONObject request = new JSONObject().put("id", id).put("op", op);
        for (int i = 0; i < fields.length; i += 2) {
            request.put((String) fields[i], fields[i + 1]);
        }
        JSONObject result = new JSONObject(host.dispatch(request.toString()));
        check(result.getBoolean("ok"), request + " failed " + result);
        return result;
    }

    private void reject(String json) throws Exception {
        JSONObject result = new JSONObject(host.dispatch(json));
        check(!result.getBoolean("ok") && !result.getString("error").isEmpty(), json);
    }

    private JSONObject await(int id, String name) throws Exception {
        long end = SystemClock.elapsedRealtime() + 8000;
        while (SystemClock.elapsedRealtime() < end) {
            JSONArray batch = new JSONArray(host.drain());
            if (batch.length() != 0) {
                JSONObject event = batch.getJSONObject(0);
                check(batch.length() == 1 && event.getInt("id") == id
                        && name.equals(event.getString("event")),
                    batch.toString());
                check(host.drain().equals("[]"), "repeated event");
                return event;
            }
            SystemClock.sleep(20);
        }
        throw new AssertionError("Missing " + name);
    }

    private void exercise() throws Exception {
        String wav = fixture(true);
        int alarm = call(0, "create").getInt("id");
        call(alarm, "setWakeMode", "mode", PowerManager.PARTIAL_WAKE_LOCK);
        call(alarm, "setAudioAttributes", "usage", AudioAttributes.USAGE_ALARM);
        call(alarm, "setLooping", "looping", true);
        call(alarm, "setDataSource", "uri", wav);
        call(alarm, "prepareAsync");
        await(alarm, "prepared");
        call(alarm, "start");
        call(alarm, "setVolume", "left", 0.01, "right", 0.02);
        SystemClock.sleep(1250);
        check(call(alarm, "isLooping").getBoolean("value")
                && call(alarm, "isPlaying").getBoolean("value"),
            "alarm stopped");
        check(host.drain().equals("[]"), "loop completed");
        try (ZxMediaPlayer other = new ZxMediaPlayer(getTargetContext())) {
            check(!new JSONObject(
                      other.dispatch("{\"op\":\"release\",\"id\":" + alarm + "}"))
                      .getBoolean("ok"),
                "cross-runtime release");
        }
        call(alarm, "release");
        reject("{\"op\":\"start\",\"id\":" + alarm + "}");

        int radio = call(0, "create").getInt("id");
        call(radio, "setAudioAttributes", "usage", AudioAttributes.USAGE_MEDIA,
            "contentType", AudioAttributes.CONTENT_TYPE_MUSIC);
        call(radio, "setWakeMode", "mode", PowerManager.PARTIAL_WAKE_LOCK);
        call(radio, "setDataSource", "uri", wav, "headers",
            new JSONObject().put("android-allow-cross-domain-redirect", "0"));
        call(radio, "prepareAsync");
        await(radio, "prepared");
        call(radio, "start");
        call(radio, "setVolume", "left", 1, "right", 1);
        call(radio, "setVolume", "left", 0, "right", 0);
        await(radio, "completion");
        check(!call(radio, "isPlaying").getBoolean("value"), "still playing");
        call(radio, "release");

        int clip = call(0, "create").getInt("id");
        String path = Uri.parse(wav).getPath();
        JSONObject source = new JSONObject().put("op", "setDataSource").put("id", clip);
        reject(source.put("path", "").toString());
        reject(source.put("path", path).put("uri", wav).toString());
        call(clip, "setDataSource", "path", path);
        call(clip, "prepareAsync");
        await(clip, "prepared");
        JSONObject seek = new JSONObject().put("op", "seekTo").put("id", clip);
        reject(seek.put("position", 200).put("mode", 4).toString());
        reject(seek.put("mode", MediaPlayer.SEEK_CLOSEST).put("position", 0.5).toString());
        reject(seek.put("position", 9007199254740992L).toString());
        call(clip, "seekTo", "position", 250L, "mode", MediaPlayer.SEEK_CLOSEST);
        long deadline = SystemClock.elapsedRealtime() + 3000;
        int position;
        do {
            SystemClock.sleep(20);
            position = call(clip, "currentPosition").getInt("value");
        } while (position == 0 && SystemClock.elapsedRealtime() < deadline);
        check(Math.abs(position - 250) <= 20, "seek position " + position);
        call(clip, "start");
        await(clip, "completion");
        call(clip, "release");
        reject(seek.put("position", 10).toString());

        int bad = call(0, "create").getInt("id");
        reject("{\"op\":\"setDataSource\",\"id\":" + bad + ",\"uri\":\"" + wav
            + ".missing\"}");
        call(bad, "setDataSource", "uri", fixture(false));
        call(bad, "prepareAsync");
        JSONObject error = await(bad, "error");
        check(error.getInt("what") != 0 && error.has("extra"), error.toString());
        call(bad, "release");
        for (int i = 0; i < 2; i++) {
            int pending = call(0, "create").getInt("id");
            call(pending, "setDataSource", "uri", wav);
            call(pending, "prepareAsync");
            if (i == 1) {
                SystemClock.sleep(400);
            }
            call(pending, "release");
        }
        check(host.drain().equals("[]"), "stale callback");
        int active = call(0, "create").getInt("id");
        call(active, "setDataSource", "uri", wav);
        call(active, "prepareAsync");
        await(active, "prepared");
        call(active, "start");
        host.close();
        reject("{\"op\":\"create\"}");
        check(host.drain().equals("[]"), "closed callbacks");
    }

    @Override
    public void onCreate(Bundle args) {
        super.onCreate(args);
        start();
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        try (ZxMediaPlayer runtime = new ZxMediaPlayer(getTargetContext())) {
            host = runtime;
            exercise();
        } catch (Throwable failure) {
            result.putString("failure", Log.getStackTraceString(failure));
            finish(Activity.RESULT_CANCELED, result);
            return;
        }
        result.putString("mediaPlayer", "PASS");
        finish(Activity.RESULT_OK, result);
    }
}
