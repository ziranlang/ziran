package com.ziran.modules;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.ByteBuffer;
import java.nio.CharBuffer;
import java.nio.charset.CharacterCodingException;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.Future;
import java.util.concurrent.ScheduledFuture;
import java.util.concurrent.ScheduledThreadPoolExecutor;
import java.util.concurrent.ThreadFactory;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import org.json.JSONArray;
import org.json.JSONObject;

/** Optional UTF-8 HTTP host. Requests enter through the C protocol validator. */
public final class Http {
    private static final ThreadFactory THREADS = task -> {
        Thread thread = new Thread(task, "ziran-http");
        thread.setDaemon(true);
        return thread;
    };
    private static final class Transfer {
        Future<?> task;
        ScheduledFuture<?> timer;
        volatile HttpURLConnection connection;
        JSONObject result;
    }
    private final HashMap<Integer, Transfer> transfers = new HashMap<>();
    private final ThreadPoolExecutor workers = new ThreadPoolExecutor(
        8, 8, 30, TimeUnit.SECONDS, new ArrayBlockingQueue<Runnable>(8), THREADS);
    private final ScheduledThreadPoolExecutor timers =
        new ScheduledThreadPoolExecutor(1, THREADS);
    private int next;
    public Http(android.app.Activity activity) {
        workers.allowCoreThreadTimeOut(true);
        timers.setRemoveOnCancelPolicy(true);
    }
    private static JSONObject state(String name) {
        JSONObject result = new JSONObject();
        try {
            result.put("state", name);
        } catch (Exception impossible) {
            throw new IllegalStateException(impossible);
        }
        return result;
    }
    private static JSONObject error(String name) {
        JSONObject result = state("error");
        try {
            result.put("error", name);
        } catch (Exception impossible) {
            throw new IllegalStateException(impossible);
        }
        return result;
    }
    private synchronized void complete(Transfer t, JSONObject result) {
        if (t.result == null)
            t.result = result;
        if (t.timer != null)
            t.timer.cancel(false);
    }
    private void stop(Transfer t) {
        if (t.timer != null)
            t.timer.cancel(false);
        if (t.task != null)
            t.task.cancel(true);
        HttpURLConnection connection = t.connection;
        if (connection != null)
            connection.disconnect();
        workers.purge();
    }
    public synchronized String call(String request) {
        try {
            JSONObject q = new JSONObject(request);
            String op = q.getString("op");
            if (op.equals("start")) {
                if (transfers.size() >= 8 || next == Integer.MAX_VALUE)
                    return error("capacity").toString();
                int id = ++next;
                Transfer t = new Transfer();
                transfers.put(id, t);
                try {
                    t.timer = timers.schedule(() -> {
                        complete(t, error("timeout"));
                        stop(t);
                    }, q.getInt("timeout"), TimeUnit.MILLISECONDS);
                    t.task = workers.submit(() -> transfer(q, t));
                } catch (RuntimeException failure) {
                    stop(t);
                    transfers.remove(id);
                    return error("capacity").toString();
                }
                return state("started").put("id", id).toString();
            }
            int id = q.getInt("id");
            Transfer t = transfers.get(id);
            if (t == null)
                return error("unknown").toString();
            if (op.equals("cancel")) {
                transfers.remove(id);
                complete(t, error("cancelled"));
                stop(t);
                return state("cancelled").toString();
            }
            if (!op.equals("poll"))
                return error("request").toString();
            if (t.result == null)
                return state("pending").toString();
            transfers.remove(id);
            return t.result.toString();
        } catch (Exception failure) {
            return error("request").toString();
        }
    }
    private void transfer(JSONObject q, Transfer t) {
        HttpURLConnection connection = null;
        try {
            connection =
                (HttpURLConnection) new URL(q.getString("url")).openConnection();
            t.connection = connection;
            if (Thread.currentThread().isInterrupted())
                return;
            connection.setInstanceFollowRedirects(false);
            connection.setConnectTimeout(q.getInt("timeout"));
            connection.setReadTimeout(q.getInt("timeout"));
            connection.setUseCaches(false);
            String method = q.getString("method");
            connection.setRequestMethod(method);
            JSONArray headers = q.getJSONArray("headers");
            for (int i = 0; i < headers.length(); i++) {
                JSONObject h = headers.getJSONObject(i);
                connection.addRequestProperty(
                    h.getString("name"), h.getString("value"));
            }
            if (!method.equals("GET") && !method.equals("HEAD")) {
                ByteBuffer encoded =
                    StandardCharsets.UTF_8.newEncoder()
                        .onMalformedInput(CodingErrorAction.REPLACE)
                        .replaceWith(new byte[] {(byte) 0xef, (byte) 0xbf, (byte) 0xbd})
                        .encode(CharBuffer.wrap(q.getString("body")));
                byte[] body = new byte[encoded.remaining()];
                encoded.get(body);
                connection.setDoOutput(true);
                connection.setFixedLengthStreamingMode(body.length);
                try (OutputStream output = connection.getOutputStream()) {
                    output.write(body);
                }
            }
            int status = connection.getResponseCode();
            if (status < 200 || status > 599) {
                complete(t, error("network"));
                return;
            }
            InputStream source = status == 204 || method.equals("HEAD") ? null
                : status >= 400 ? connection.getErrorStream()
                                : connection.getInputStream();
            ByteArrayOutputStream body = new ByteArrayOutputStream();
            int max = q.getInt("maxBytes");
            if (source != null)
                try (InputStream input = source) {
                    byte[] buffer = new byte[8192];
                    int n;
                    while ((n = input.read(buffer)) != -1) {
                        if (n > max - body.size()) {
                            complete(t, error("size"));
                            return;
                        }
                        body.write(buffer, 0, n);
                    }
                }
            String text;
            try {
                text = StandardCharsets.UTF_8.newDecoder()
                           .onMalformedInput(CodingErrorAction.REPORT)
                           .onUnmappableCharacter(CodingErrorAction.REPORT)
                           .decode(ByteBuffer.wrap(body.toByteArray()))
                           .toString();
            } catch (CharacterCodingException malformed) {
                complete(t, error("utf8"));
                return;
            }
            complete(t, state("done").put("status", status).put("body", text));
        } catch (java.net.SocketTimeoutException failure) {
            complete(t, error("timeout"));
        } catch (Exception failure) {
            complete(t, error("network"));
        } finally {
            if (connection != null)
                connection.disconnect();
            t.connection = null;
        }
    }
    public synchronized void close() {
        for (Transfer t : transfers.values()) {
            complete(t, error("cancelled"));
            stop(t);
        }
        transfers.clear();
        workers.shutdownNow();
        timers.shutdownNow();
    }
}
