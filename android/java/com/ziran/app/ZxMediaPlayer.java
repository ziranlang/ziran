package com.ziran.app;

import android.content.Context;
import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.HandlerThread;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.Iterator;
import java.util.Map;
import java.util.concurrent.Callable;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.FutureTask;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

/**
 * One runtime's players. Android requires all access on the player's creation thread.
 */
public final class ZxMediaPlayer implements AutoCloseable {
    private final Context context;
    private final Map<Integer, MediaPlayer> players = new HashMap<>();
    private final ArrayList<JSONObject> events = new ArrayList<>();
    private final HandlerThread thread = new HandlerThread("ZX MediaPlayer");
    private Handler handler;
    private boolean closed;
    private int nextId = 1;

    public ZxMediaPlayer(Context context) {
        this.context = context.getApplicationContext();
    }

    private String run(Callable<String> command) {
        if (handler == null) {
            thread.start();
            handler = new Handler(thread.getLooper());
        }
        FutureTask<String> task = new FutureTask<>(command);
        if (!handler.post(task)) {
            throw new IllegalStateException("MediaPlayer thread stopped");
        }
        // A dispatched operation may already own resources when interrupted.
        boolean interrupted = false;
        try {
            while (true) {
                try {
                    return task.get();
                } catch (InterruptedException e) {
                    interrupted = true;
                } catch (ExecutionException e) {
                    throw new IllegalStateException(e.getCause());
                }
            }
        } finally {
            if (interrupted) {
                Thread.currentThread().interrupt();
            }
        }
    }

    private void enqueue(
        int id, MediaPlayer player, String event, int what, int extra) {
        if (players.get(id) != player) {
            return;
        }
        try {
            JSONObject item = new JSONObject().put("id", id).put("event", event);
            if (event.equals("error")) {
                item.put("what", what).put("extra", extra);
            }
            events.add(item);
        } catch (JSONException impossible) {
            throw new AssertionError(impossible);
        }
    }

    private int create() {
        if (nextId <= 0) {
            throw new IllegalStateException("Player IDs exhausted");
        }
        int id = nextId++;
        MediaPlayer player = new MediaPlayer();
        player.setOnPreparedListener(p -> enqueue(id, p, "prepared", 0, 0));
        player.setOnCompletionListener(p -> enqueue(id, p, "completion", 0, 0));
        player.setOnErrorListener((p, what, extra) -> {
            enqueue(id, p, "error", what, extra);
            return true;
        });
        players.put(id, player);
        return id;
    }

    private static <T> T field(JSONObject json, String key, Class<T> type)
        throws JSONException {
        Object value = json.get(key);
        if (!type.isInstance(value)) {
            throw new JSONException("Invalid " + key);
        }
        return type.cast(value);
    }

    private static int integer(JSONObject json, String key) throws JSONException {
        Number number = field(json, key, Number.class);
        if (number.doubleValue() != number.intValue()) {
            throw new JSONException("Invalid integer " + key);
        }
        return number.intValue();
    }

    private static float gain(JSONObject json, String key) throws JSONException {
        double value = field(json, key, Number.class).doubleValue();
        if (!(value >= 0 && value <= 1)) {
            throw new JSONException("Invalid gain " + key);
        }
        return (float) value;
    }

    private void source(MediaPlayer player, JSONObject request) throws Exception {
        if (request.has("path")) {
            String path = field(request, "path", String.class);
            if (path.isEmpty() || request.has("uri") || request.has("headers")) {
                throw new JSONException("Invalid path source");
            }
            player.setDataSource(path);
            return;
        }
        String uri = field(request, "uri", String.class);
        if (uri.isEmpty()) {
            throw new JSONException("Empty uri");
        }
        Map<String, String> headers = null;
        if (request.has("headers")) {
            JSONObject values = request.getJSONObject("headers");
            headers = new HashMap<>();
            for (Iterator<String> keys = values.keys(); keys.hasNext();) {
                String name = keys.next();
                headers.put(name, field(values, name, String.class));
            }
        }
        player.setDataSource(context, Uri.parse(uri), headers);
    }

    private String execute(JSONObject request) throws Exception {
        String op = field(request, "op", String.class);
        JSONObject result = new JSONObject().put("ok", true);
        if (op.equals("create")) {
            return result.put("id", create()).toString();
        }
        int id = integer(request, "id");
        MediaPlayer player = players.get(id);
        if (player == null) {
            throw new IllegalArgumentException("Unknown player " + id);
        }
        switch (op) {
            case "setAudioAttributes":
                AudioAttributes.Builder attributes =
                    new AudioAttributes.Builder().setUsage(integer(request, "usage"));
                if (request.has("contentType")) {
                    attributes.setContentType(integer(request, "contentType"));
                }
                player.setAudioAttributes(attributes.build());
                break;
            case "setWakeMode":
                player.setWakeMode(context, integer(request, "mode"));
                break;
            case "setLooping":
                player.setLooping(field(request, "looping", Boolean.class));
                break;
            case "setDataSource":
                source(player, request);
                break;
            case "currentPosition":
                result.put("value", player.getCurrentPosition());
                break;
            case "seekTo":
                if (Build.VERSION.SDK_INT < 26) {
                    throw new UnsupportedOperationException("Seek modes require API 26");
                }
                double position = field(request, "position", Number.class).doubleValue();
                int mode = integer(request, "mode");
                if (position != (long) position || Math.abs(position) > 9007199254740991L
                    || mode < MediaPlayer.SEEK_PREVIOUS_SYNC || mode > MediaPlayer.SEEK_CLOSEST) {
                    throw new JSONException("Invalid seek");
                }
                player.seekTo((long) position, mode);
                break;
            case "prepareAsync":
                player.prepareAsync();
                break;
            case "start":
                player.start();
                break;
            case "setVolume":
                player.setVolume(gain(request, "left"), gain(request, "right"));
                break;
            case "isLooping":
                result.put("value", player.isLooping());
                break;
            case "isPlaying":
                result.put("value", player.isPlaying());
                break;
            case "release":
                players.remove(id);
                events.removeIf(item -> item.optInt("id") == id);
                player.release();
                break;
            default:
                throw new IllegalArgumentException(
                    "Unknown MediaPlayer operation " + op);
        }
        return result.toString();
    }

    public synchronized String dispatch(String json) {
        if (closed) {
            return "{\"ok\":false,\"error\":\"MediaPlayer host closed\"}";
        }
        return run(() -> {
            try {
                return execute(new JSONObject(json));
            } catch (Exception e) {
                return "{\"ok\":false,\"error\":" + JSONObject.quote(e.toString())
                    + "}";
            }
        });
    }

    public synchronized String drain() {
        if (closed || handler == null) {
            return "[]";
        }
        return run(() -> {
            String result = new JSONArray(events).toString();
            events.clear();
            return result;
        });
    }

    @Override
    public synchronized void close() {
        if (closed || handler == null) {
            closed = true;
            return;
        }
        closed = true;
        try {
            run(() -> {
                for (MediaPlayer player : players.values()) {
                    player.release();
                }
                players.clear();
                events.clear();
                return null;
            });
        } finally {
            thread.quit();
        }
    }
}
