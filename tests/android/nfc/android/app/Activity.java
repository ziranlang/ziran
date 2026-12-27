package android.app;

import android.content.Context;
import android.nfc.NfcAdapter;
import java.util.concurrent.ConcurrentLinkedQueue;

public class Activity extends Context {
    public NfcAdapter adapter;
    private final Thread ui = Thread.currentThread();
    private final ConcurrentLinkedQueue<Runnable> pending =
        new ConcurrentLinkedQueue<>();

    public void runOnUiThread(Runnable action) {
        if (Thread.currentThread() == ui) {
            action.run();
        } else {
            pending.add(action);
        }
    }

    public void drain() {
        Runnable action;
        while ((action = pending.poll()) != null) {
            action.run();
        }
    }
}
