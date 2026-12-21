package com.ziran.app;

import android.os.SystemClock;

/** Explicit development-build diagnostic. No app content enters the records. */
final class InputTiming {
    static final boolean ENABLED = false;
    private static long sequence;

    interface Begin {
        void run(
            long id, long eventUptime, long receivedUptime, long before, long after);
    }

    static Runnable wrap(Runnable action, long eventUptime, Begin begin, Runnable end) {
        long id = ++sequence;
        long before = System.nanoTime();
        long receivedUptime = SystemClock.uptimeMillis();
        long after = System.nanoTime();
        return () -> {
            begin.run(id, eventUptime, receivedUptime, before, after);
            try {
                action.run();
            } finally {
                end.run();
            }
        };
    }

    private InputTiming() {
    }
}
