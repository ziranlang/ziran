package com.ziran.app;

import android.app.Activity;
import android.nfc.NfcAdapter;
import android.nfc.Tag;
import java.util.Objects;

/**
 * One reader per Activity. Call all methods on the UI thread, including lifecycle
 * hooks.
 */
public final class ZxNfc implements AutoCloseable {
    public interface Listener {
        /** Raw tag identity on the UI thread. Null or empty means no usable ID. */
        void onTag(byte[] id);
    }

    private static final int FLAGS = NfcAdapter.FLAG_READER_NFC_A
        | NfcAdapter.FLAG_READER_NFC_B | NfcAdapter.FLAG_READER_NFC_F
        | NfcAdapter.FLAG_READER_NFC_V | NfcAdapter.FLAG_READER_SKIP_NDEF_CHECK;
    private final Activity activity;
    private final NfcAdapter adapter;
    private boolean resumed;
    private boolean closed;
    private Listener listener;
    private NfcAdapter.ReaderCallback reader;

    public ZxNfc(Activity activity) {
        this.activity = activity;
        adapter = NfcAdapter.getDefaultAdapter(activity);
    }

    public boolean available() {
        return adapter != null;
    }

    public boolean enabled() {
        return available() && adapter.isEnabled();
    }

    /**
     * Replace any request. An accepted request reads only between onResume and
     * onPause.
     */
    public boolean start(Listener listener) {
        Objects.requireNonNull(listener);
        stop();
        if (closed || !enabled()) {
            return false;
        }
        this.listener = listener;
        if (resumed) {
            register();
        }
        return true;
    }

    public void onResume() {
        resumed = true;
        if (listener != null && reader == null && enabled()) {
            register();
        }
    }

    private void register() {
        // Each registration has a distinct identity, even when resuming the same
        // listener.
        NfcAdapter.ReaderCallback next = new NfcAdapter.ReaderCallback() {
            @Override
            public void onTagDiscovered(Tag tag) {
                byte[] raw = tag.getId();
                byte[] id = raw == null ? null : raw.clone();
                activity.runOnUiThread(() -> {
                    if (reader == this) {
                        listener.onTag(id);
                    }
                });
            }
        };
        try {
            adapter.enableReaderMode(activity, next, FLAGS, null);
            reader = next;
        } catch (RuntimeException failure) {
            listener = null;
            throw failure;
        }
    }

    private void unregister() {
        if (reader != null) {
            reader = null;
            adapter.disableReaderMode(activity);
        }
    }

    public void onPause() {
        resumed = false;
        unregister();
    }

    public void stop() {
        listener = null;
        unregister();
    }

    @Override
    public void close() {
        closed = true;
        stop();
    }
}
