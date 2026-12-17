package com.ziran.app;

import java.util.concurrent.TimeUnit;

/** Main-thread work for providers called from the ZX runtime or a game thread. */
public final class MainThread {
    private MainThread() {
    }

    /**
     * Runs the command on the main thread and waits up to the timeout. A main
     * thread that is waiting for the ZX runtime runs these commands meanwhile.
     * Returns false, and never runs the command later, when the wait expired.
     */
    public static boolean run(Runnable command, long timeout, TimeUnit unit)
        throws InterruptedException {
        return ZxRuntimeThread.uiRun(command, unit.toNanos(timeout));
    }
}
