package com.ziran.modules;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.CancellationSignal;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import com.ziran.app.ResultActivity;
import java.io.ByteArrayOutputStream;
import java.io.Closeable;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.nio.charset.CodingErrorAction;
import java.nio.charset.StandardCharsets;
import org.json.JSONArray;
import org.json.JSONObject;

/** Optional Storage Access Framework picker. The C protocol validates requests. */
public final class Files {
    private static final class Job {
        int id, request;
        JSONObject query, result;
        final CancellationSignal signal = new CancellationSignal();
        volatile boolean cancelled;
        volatile Closeable stream;
        Thread worker;
    }
    private final ResultActivity activity;
    private Job current;
    private int next;
    private boolean closed;
    public Files(Activity owner) {
        activity = (ResultActivity) owner;
    }
    private static JSONObject state(String name) {
        JSONObject value = new JSONObject();
        try {
            value.put("state", name);
        } catch (Exception e) {
            throw new IllegalStateException(e);
        }
        return value;
    }
    private static JSONObject error(String name) {
        JSONObject value = state("error");
        try {
            value.put("error", name);
        } catch (Exception e) {
            throw new IllegalStateException(e);
        }
        return value;
    }
    private synchronized void complete(Job job, JSONObject result) {
        if (current != job)
            return;
        if (job.cancelled || closed)
            current = null;
        else
            job.result = result;
    }
    private void selected(Job job, int code, Intent data) {
        synchronized (this) {
            if (current != job || job.cancelled || closed)
                return;
            if (code != Activity.RESULT_OK) {
                complete(job, state("cancelled"));
                return;
            }
            Uri uri = data == null ? null : data.getData();
            if (uri == null) {
                complete(job, error("io"));
                return;
            }
            job.worker = new Thread(() -> transfer(job, uri), "ziran-files");
            job.worker.start();
        }
    }
    private void transfer(Job job, Uri uri) {
        JSONObject result;
        try {
            String name;
            try (Cursor cursor = activity.getContentResolver().query(uri,
                     new String[] {OpenableColumns.DISPLAY_NAME}, null, null, null,
                     job.signal)) {
                if (cursor == null || !cursor.moveToFirst())
                    throw new java.io.IOException("Missing document name");
                name = cursor.getString(0);
            }
            if (name == null || name.getBytes(StandardCharsets.UTF_8).length > 1024)
                throw new java.io.IOException("Invalid document name");
            String contents = "";
            if (job.query.getString("op").equals("save")) {
                byte[] bytes =
                    job.query.getString("text").getBytes(StandardCharsets.UTF_8);
                try {
                    ParcelFileDescriptor descriptor =
                        activity.getContentResolver().openFileDescriptor(
                            uri, "wt", job.signal);
                    if (descriptor == null)
                        throw new java.io.IOException("Cannot open document");
                    try (OutputStream stream =
                             new ParcelFileDescriptor.AutoCloseOutputStream(
                                 descriptor)) {
                        job.stream = stream;
                        if (job.cancelled)
                            throw new java.io.IOException("Cancelled");
                        stream.write(bytes);
                        stream.flush();
                    }
                } finally {
                    java.util.Arrays.fill(bytes, (byte) 0);
                }
            } else {
                int limit = job.query.getInt("maxBytes");
                ParcelFileDescriptor descriptor =
                    activity.getContentResolver().openFileDescriptor(
                        uri, "r", job.signal);
                if (descriptor == null)
                    throw new java.io.IOException("Cannot open document");
                byte[] bytes;
                try (InputStream stream =
                         new ParcelFileDescriptor.AutoCloseInputStream(descriptor)) {
                    job.stream = stream;
                    ByteArrayOutputStream output = new ByteArrayOutputStream();
                    byte[] chunk = new byte[8192];
                    int size = 0;
                    while (true) {
                        if (job.cancelled)
                            throw new java.io.IOException("Cancelled");
                        int count = stream.read(
                            chunk, 0, Math.min(chunk.length, limit + 1 - size));
                        if (count < 0)
                            break;
                        size += count;
                        if (size > limit) {
                            complete(job, error("size"));
                            return;
                        }
                        output.write(chunk, 0, count);
                    }
                    bytes = output.toByteArray();
                }
                try {
                    contents = StandardCharsets.UTF_8.newDecoder()
                                   .onMalformedInput(CodingErrorAction.REPORT)
                                   .onUnmappableCharacter(CodingErrorAction.REPORT)
                                   .decode(ByteBuffer.wrap(bytes))
                                   .toString();
                } catch (java.nio.charset.CharacterCodingException e) {
                    complete(job, error("utf8"));
                    return;
                } finally {
                    java.util.Arrays.fill(bytes, (byte) 0);
                }
            }
            result = state("done");
            result.put("name", name);
            result.put("text", contents);
        } catch (SecurityException e) {
            result = error("permission");
        } catch (Exception e) {
            result = error("io");
        } finally {
            job.stream = null;
            try {
                job.query.put("text", "");
            } catch (Exception ignored) {
            }
        }
        complete(job, result);
    }
    private static void interrupt(Job job) {
        job.signal.cancel();
        Closeable stream = job.stream;
        if (stream != null)
            try {
                stream.close();
            } catch (Exception ignored) {
            }
        if (job.worker != null)
            job.worker.interrupt();
    }
    public synchronized String call(String request) {
        if (closed)
            return error("closed").toString();
        if (Looper.myLooper() != Looper.getMainLooper())
            return error("unavailable").toString();
        try {
            if (request.length() > 6300000)
                return error("request").toString();
            JSONObject query = new JSONObject(request);
            String op = query.getString("op");
            if (op.equals("open") || op.equals("save")) {
                if (current != null)
                    return error("busy").toString();
                if (next == Integer.MAX_VALUE)
                    return error("capacity").toString();
                Job job = new Job();
                job.id = ++next;
                job.query = query;
                Intent intent =
                    new Intent(op.equals("open") ? Intent.ACTION_OPEN_DOCUMENT
                                                 : Intent.ACTION_CREATE_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                JSONArray types = query.getJSONArray("types");
                String[] mime = new String[types.length()];
                for (int i = 0; i < mime.length; i++)
                    mime[i] = types.getString(i);
                intent.setType(op.equals("save") ? mime[0] : "*/*");
                intent.putExtra(Intent.EXTRA_MIME_TYPES, mime);
                if (op.equals("save"))
                    intent.putExtra(Intent.EXTRA_TITLE, query.getString("name"));
                try {
                    job.request = activity.registerResult(
                        (code, data) -> selected(job, code, data));
                    current = job;
                    activity.startActivityForResult(intent, job.request);
                } catch (Exception e) {
                    activity.removeResult(job.request);
                    current = null;
                    return error(
                        e instanceof SecurityException ? "permission" : "unavailable")
                        .toString();
                }
                JSONObject result = state("started");
                result.put("id", job.id);
                return result.toString();
            }
            if (!op.equals("poll") && !op.equals("cancel"))
                return error("request").toString();
            long id = query.getLong("id");
            if (id < 1 || id > Integer.MAX_VALUE)
                return error("request").toString();
            Job job = current;
            if (job == null || job.id != id || job.cancelled)
                return error("unknown").toString();
            if (op.equals("cancel")) {
                job.cancelled = true;
                if (job.worker == null) {
                    activity.removeResult(job.request);
                    activity.finishActivity(job.request);
                    current = null;
                } else {
                    interrupt(job);
                    if (job.result != null)
                        current = null;
                }
                return state("cancelled").toString();
            }
            if (job.result == null)
                return state("pending").toString();
            current = null;
            return job.result.toString();
        } catch (Exception e) {
            return error("request").toString();
        }
    }
    public void close() {
        Job job;
        synchronized (this) {
            closed = true;
            job = current;
            current = null;
            if (job != null) {
                job.cancelled = true;
                activity.removeResult(job.request);
                if (job.worker == null)
                    activity.finishActivity(job.request);
                interrupt(job);
            }
        }
        if (job != null && job.worker != null) {
            boolean interrupted = false;
            while (job.worker.isAlive())
                try {
                    job.worker.join();
                } catch (InterruptedException e) {
                    interrupted = true;
                }
            if (interrupted)
                Thread.currentThread().interrupt();
        }
    }
}
