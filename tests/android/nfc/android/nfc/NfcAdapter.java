package android.nfc;

import android.app.Activity;
import android.content.Context;
import android.os.Bundle;

public final class NfcAdapter {
    public static final int FLAG_READER_NFC_A = 1;
    public static final int FLAG_READER_NFC_B = 2;
    public static final int FLAG_READER_NFC_F = 4;
    public static final int FLAG_READER_NFC_V = 8;
    public static final int FLAG_READER_SKIP_NDEF_CHECK = 128;

    public interface ReaderCallback {
        void onTagDiscovered(Tag tag);
    }

    public boolean enabled = true;
    public ReaderCallback reader;
    public int flags;
    public int starts;
    public int stops;
    private Activity owner;

    public static NfcAdapter getDefaultAdapter(Context context) {
        return ((Activity) context).adapter;
    }

    public boolean isEnabled() {
        return enabled;
    }

    public void enableReaderMode(
        Activity activity, ReaderCallback callback, int flags, Bundle extras) {
        if (!enabled || activity.adapter != this || callback == null) {
            throw new AssertionError("Invalid reader registration");
        }
        owner = activity;
        reader = callback;
        this.flags = flags;
        starts++;
    }

    public void disableReaderMode(Activity activity) {
        if (owner != activity || reader == null) {
            throw new AssertionError("No active reader for this activity");
        }
        owner = null;
        reader = null;
        stops++;
    }
}
