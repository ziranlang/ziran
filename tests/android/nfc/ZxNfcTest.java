package com.ziran.app;

import android.app.Activity;
import android.nfc.NfcAdapter;
import android.nfc.NfcAdapter.ReaderCallback;
import android.nfc.Tag;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.concurrent.FutureTask;

public final class ZxNfcTest {
    private static void check(boolean condition, String message) {
        if (!condition) {
            throw new AssertionError(message);
        }
    }

    // Complete the reader callback but leave UI work pending until the test drains it.
    private static void scan(ReaderCallback reader, byte[] id) throws Exception {
        FutureTask<Void> task =
            new FutureTask<>(() -> reader.onTagDiscovered(new Tag(id)), null);
        new Thread(task, "NFC reader").start();
        task.get();
    }

    private static void availability() {
        Activity activity = new Activity();
        ZxNfc.Listener unexpected = id -> {
            throw new AssertionError("Unexpected tag");
        };
        try (ZxNfc nfc = new ZxNfc(activity)) {
            check(!nfc.available() && !nfc.enabled(), "No adapter");
            nfc.onResume();
            check(!nfc.start(unexpected), "Accepted request without hardware");
            nfc.onPause();
            nfc.stop();
        }

        NfcAdapter adapter = new NfcAdapter();
        activity.adapter = adapter;
        adapter.enabled = false;
        try (ZxNfc nfc = new ZxNfc(activity)) {
            check(nfc.available() && !nfc.enabled(), "Disabled hardware is present");
            check(!nfc.start(unexpected), "Accepted disabled request");
            adapter.enabled = true;
            nfc.onResume();
            check(nfc.enabled() && adapter.starts == 0,
                "Rejected request survived resume");
            nfc.onPause();
            check(nfc.start(unexpected), "Request after enabling");
            adapter.enabled = false;
            nfc.onResume();
            check(adapter.starts == 0, "Started after NFC was disabled");
        }
    }

    private static void lifecycle() throws Exception {
        Activity activity = new Activity();
        NfcAdapter adapter = new NfcAdapter();
        activity.adapter = adapter;
        ZxNfc nfc = new ZxNfc(activity);
        Thread ui = Thread.currentThread();
        List<byte[]> tags = new ArrayList<>();
        ZxNfc.Listener listener = id -> {
            check(Thread.currentThread() == ui, "Tag delivered off UI thread");
            tags.add(id);
        };
        check(nfc.start(listener), "Paused request rejected");
        check(adapter.starts == 0, "Started before resume");
        nfc.onResume();
        nfc.onResume();
        check(
            adapter.starts == 1 && adapter.reader != null, "Expected one registration");
        int flags = NfcAdapter.FLAG_READER_NFC_A | NfcAdapter.FLAG_READER_NFC_B
            | NfcAdapter.FLAG_READER_NFC_F | NfcAdapter.FLAG_READER_NFC_V
            | NfcAdapter.FLAG_READER_SKIP_NDEF_CHECK;
        check(adapter.flags == flags, "Reader flags differ from Sleep ScanChallenge");

        ReaderCallback first = adapter.reader;
        byte[] raw = {0, -1, 42};
        scan(first, raw);
        raw[0] = 7;
        scan(first, null);
        scan(first, new byte[0]);
        check(tags.isEmpty(), "Delivered before UI dispatch");
        activity.drain();
        check(tags.size() == 3, "Missing or duplicate tags");
        check(Arrays.equals(tags.get(0), new byte[] {0, -1, 42}),
            "ID not copied before dispatch");
        check(tags.get(1) == null && tags.get(2).length == 0,
            "Null and empty IDs must survive");
        tags.clear();

        scan(first, raw);
        nfc.onPause();
        nfc.onPause();
        check(adapter.reader == null && adapter.stops == 1, "Pause cleanup");
        nfc.onResume();
        scan(first, raw);
        activity.drain();
        check(tags.isEmpty(), "Previous registration reached resumed listener");
        ReaderCallback resumed = adapter.reader;
        scan(resumed, raw);
        activity.drain();
        check(tags.size() == 1, "Resume lost listener");
        tags.clear();

        scan(resumed, raw);
        List<byte[]> replacement = new ArrayList<>();
        check(nfc.start(replacement::add), "Replacement rejected");
        scan(resumed, raw);
        scan(adapter.reader, raw);
        activity.drain();
        check(tags.isEmpty() && replacement.size() == 1, "Stale tag after replacement");

        ReaderCallback stopped = adapter.reader;
        scan(stopped, raw);
        nfc.stop();
        nfc.stop();
        nfc.onPause();
        nfc.onResume();
        check(adapter.reader == null, "Stopped request resumed");
        check(nfc.start(listener), "Restart rejected");
        scan(stopped, raw);
        activity.drain();
        check(tags.isEmpty() && replacement.size() == 1, "Stale tag after stop");

        ReaderCallback closed = adapter.reader;
        scan(closed, raw);
        nfc.close();
        nfc.close();
        nfc.onPause();
        nfc.onResume();
        check(
            !nfc.start(listener) && adapter.reader == null, "Closed reader restarted");
        scan(closed, raw);
        activity.drain();
        check(tags.isEmpty(), "Stale tag after close");
        check(adapter.starts == adapter.stops, "Unbalanced reader cleanup");
    }

    public static void main(String[] args) throws Exception {
        availability();
        lifecycle();
        System.out.println("PASS ZxNfc JVM lifecycle");
    }
}
