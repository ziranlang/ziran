package com.ziran.app;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Build;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.Map;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/** Audio focus requests and pending listener notifications for one runtime. */
public final class ZxAudioFocus implements AutoCloseable {
    private final AudioManager manager;
    private final Map<Integer, AudioFocusRequest> requests = new HashMap<>();
    private final ArrayList<JSONObject> events = new ArrayList<>();
    private boolean closed;

    public ZxAudioFocus(Context context) {
        manager = context.getApplicationContext().getSystemService(AudioManager.class);
    }

    private final class Listener implements AudioManager.OnAudioFocusChangeListener {
        private final int id;
        private AudioFocusRequest focus;

        Listener(int id) {
            this.id = id;
        }

        @Override
        public void onAudioFocusChange(int change) {
            synchronized (ZxAudioFocus.this) {
                // A queued callback can outlive abandonment and reuse of this ID.
                if (requests.get(id) != focus) {
                    return;
                }
                try {
                    events.add(new JSONObject().put("id", id).put("change", change));
                } catch (JSONException impossible) {
                    throw new AssertionError(impossible);
                }
            }
        }
    }

    private static int integer(JSONObject json, String key) throws JSONException {
        Object value = json.get(key);
        if (!(value instanceof Integer)) {
            throw new JSONException("Invalid integer " + key);
        }
        return (Integer) value;
    }

    private int request(int id, JSONObject json) throws JSONException {
        if (requests.containsKey(id)) {
            throw new IllegalArgumentException("Focus ID already registered");
        }
        Object pause = json.get("willPauseWhenDucked");
        if (!(pause instanceof Boolean)) {
            throw new JSONException("Invalid willPauseWhenDucked");
        }
        int usage = integer(json, "usage");
        int content = integer(json, "contentType");
        AudioAttributes attributes = new AudioAttributes.Builder()
                                         .setUsage(usage)
                                         .setContentType(content)
                                         .build();
        if (attributes.getUsage() != usage || attributes.getContentType() != content) {
            throw new IllegalArgumentException("Unsupported audio attributes");
        }
        Listener listener = new Listener(id);
        AudioFocusRequest focus = new AudioFocusRequest.Builder(integer(json, "gain"))
                                      .setAudioAttributes(attributes)
                                      .setWillPauseWhenDucked((Boolean) pause)
                                      .setOnAudioFocusChangeListener(listener)
                                      .build();
        listener.focus = focus;
        int result = manager.requestAudioFocus(focus);
        if (result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
            requests.put(id, focus);
        }
        return result;
    }

    private int abandon(int id) {
        AudioFocusRequest focus = requests.get(id);
        if (focus == null) {
            throw new IllegalArgumentException("Unknown focus ID");
        }
        int result = manager.abandonAudioFocusRequest(focus);
        if (result == AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
            requests.remove(id);
            events.removeIf(event -> event.optInt("id") == id);
        }
        return result;
    }

    public synchronized String dispatch(String json) {
        try {
            if (closed || Build.VERSION.SDK_INT < 26 || manager == null) {
                throw new IllegalStateException(
                    "Audio focus host closed or unavailable");
            }
            JSONObject command = new JSONObject(json);
            int id = integer(command, "id");
            if (id <= 0) {
                throw new IllegalArgumentException("Invalid focus ID");
            }
            int result;
            switch (command.getString("op")) {
                case "request":
                    result = request(id, command);
                    break;
                case "abandon":
                    result = abandon(id);
                    break;
                default:
                    throw new IllegalArgumentException("Unknown audio focus operation");
            }
            return new JSONObject().put("ok", true).put("value", result).toString();
        } catch (Exception e) {
            return "{\"ok\":false,\"error\":" + JSONObject.quote(e.toString()) + "}";
        }
    }

    public synchronized String drain() {
        String result = new JSONArray(events).toString();
        events.clear();
        return result;
    }

    @Override
    public synchronized void close() {
        closed = true;
        events.clear();
        for (AudioFocusRequest focus : requests.values()) {
            manager.abandonAudioFocusRequest(focus);
        }
        requests.clear();
    }
}
