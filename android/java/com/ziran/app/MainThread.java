package com.ziran.app;

import java.util.concurrent.TimeUnit;

public final class MainThread {
    private MainThread() {
    }

    public static boolean run(Runnable command, long timeout, TimeUnit unit)
        throws InterruptedException {
        return ZxRuntimeThread.uiRun(command, unit.toNanos(timeout));
    }
}
