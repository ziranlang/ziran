package org.ziranlang.audiofocus.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.media.AudioManager;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import com.ziran.app.ZxAudioFocus;
import org.json.JSONArray;
import org.json.JSONObject;

/** Two independent focus clients, with no player or audio output. */
public final class Probe extends Instrumentation {
    private static void check(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    private static String request(int gain) throws Exception {
        return new JSONObject()
            .put("op", "request")
            .put("id", 7)
            .put("gain", gain)
            .put("usage", 1)
            .put("contentType", 2)
            .put("willPauseWhenDucked", true)
            .toString();
    }

    private void grant(ZxAudioFocus host, int gain) throws Exception {
        AudioManager audio = getTargetContext().getSystemService(AudioManager.class);
        check(audio.getMode() == AudioManager.MODE_NORMAL && !audio.isMusicActive()
                && audio.getActivePlaybackConfigurations().isEmpty()
                && audio.getActiveRecordingConfigurations().isEmpty(),
            "Audio busy");
        success(host, request(gain));
    }

    private static void success(ZxAudioFocus host, String command) throws Exception {
        JSONObject reply = new JSONObject(host.dispatch(command));
        check(reply.getBoolean("ok")
                && reply.getInt("value") == AudioManager.AUDIOFOCUS_REQUEST_GRANTED,
            reply.toString());
    }

    private static void reject(ZxAudioFocus host, String command) throws Exception {
        JSONObject reply = new JSONObject(host.dispatch(command));
        check(!reply.getBoolean("ok") && !reply.getString("error").isEmpty(),
            reply.toString());
    }

    private static void expect(ZxAudioFocus host, int change) throws Exception {
        long deadline = SystemClock.elapsedRealtime() + 3000;
        while (SystemClock.elapsedRealtime() < deadline) {
            JSONArray events = new JSONArray(host.drain());
            if (events.length() != 0) {
                JSONObject event = events.getJSONObject(0);
                check(events.length() == 1 && event.getInt("id") == 7
                        && event.getInt("change") == change,
                    events.toString());
                check(host.drain().equals("[]"), "Duplicate event");
                return;
            }
            SystemClock.sleep(10);
        }
        throw new AssertionError("Missing change " + change);
    }

    @Override
    public void onCreate(Bundle args) {
        super.onCreate(args);
        start();
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        String abandon = "{\"op\":\"abandon\",\"id\":7}";
        try (ZxAudioFocus sleep = new ZxAudioFocus(getTargetContext());
            ZxAudioFocus other = new ZxAudioFocus(getTargetContext())) {
            reject(sleep, abandon);
            reject(sleep, request(0));
            reject(sleep, request(1).replace("true", "1"));
            grant(sleep, AudioManager.AUDIOFOCUS_GAIN);
            reject(sleep, request(1));
            grant(other, AudioManager.AUDIOFOCUS_GAIN_TRANSIENT_MAY_DUCK);
            expect(sleep, AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK);
            success(other, abandon);
            expect(sleep, AudioManager.AUDIOFOCUS_GAIN);
            grant(other, AudioManager.AUDIOFOCUS_GAIN_TRANSIENT);
            expect(sleep, AudioManager.AUDIOFOCUS_LOSS_TRANSIENT);
            other.close();
            expect(sleep, AudioManager.AUDIOFOCUS_GAIN);
            reject(other, request(1));
            try (ZxAudioFocus permanent = new ZxAudioFocus(getTargetContext())) {
                grant(permanent, AudioManager.AUDIOFOCUS_GAIN);
                expect(sleep, AudioManager.AUDIOFOCUS_LOSS);
                success(sleep, abandon);
                check(permanent.drain().equals("[]"), "Cross-runtime event");
            }
        } catch (Throwable failure) {
            result.putString("failure", Log.getStackTraceString(failure));
            finish(Activity.RESULT_CANCELED, result);
            return;
        }
        result.putString("audioFocus", "PASS");
        finish(Activity.RESULT_OK, result);
    }
}
