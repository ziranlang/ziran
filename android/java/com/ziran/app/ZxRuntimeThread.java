package com.ziran.app;

import android.os.Handler;
import android.os.Looper;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.Callable;
import java.util.concurrent.ExecutionException;
import java.util.concurrent.FutureTask;
import java.util.concurrent.Semaphore;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;
import java.util.concurrent.atomic.AtomicBoolean;

final class ZxRuntimeThread {
    private static final Handler ui = new Handler(Looper.getMainLooper());
    private static final ArrayBlockingQueue<FutureTask<?>> uiCommands =
        new ArrayBlockingQueue<>(32);
    private static int uiCommandDepth;

    private static void runUi(FutureTask<?> command) {
        uiCommandDepth++;
        try {
            command.run();
        } finally {
            uiCommandDepth--;
        }
    }

    static <T> T uiCall(Callable<T> command) {
        if (Looper.myLooper() == Looper.getMainLooper()) {
            try {
                return command.call();
            } catch (RuntimeException | Error error) {
                throw error;
            } catch (Exception error) {
                throw new IllegalStateException(error);
            }
        }
        FutureTask<T> result = new FutureTask<>(command);
        submitUi(result);
        return await(result);
    }

    static boolean uiRun(Runnable command, long timeoutNanos)
        throws InterruptedException {
        if (Looper.myLooper() == Looper.getMainLooper()) {
            command.run();
            return true;
        }
        FutureTask<Void> result = new FutureTask<>(command, null);
        submitUi(result);
        try {
            try {
                result.get(timeoutNanos, TimeUnit.NANOSECONDS);
            } catch (TimeoutException late) {
                uiCommands.remove(result);
                if (result.cancel(false))
                    return false;
                result.get();
            }
            return true;
        } catch (ExecutionException error) {
            Throwable cause = error.getCause();
            if (cause instanceof RuntimeException)
                throw (RuntimeException) cause;
            if (cause instanceof Error)
                throw (Error) cause;
            throw new IllegalStateException(cause);
        }
    }

    private static void submitUi(FutureTask<?> result) {
        if (!uiCommands.offer(result))
            throw new IllegalStateException("ZX UI command queue is full");
        if (!ui.post(() -> {
                uiCommands.remove(result);
                runUi(result);
            })) {
            uiCommands.remove(result);
            throw new IllegalStateException("ZX UI command queue is closed");
        }
    }

    private static <T> T await(FutureTask<T> result) {
        return await(result, Long.MAX_VALUE);
    }

    /** Null when RESULT takes longer than NANOS. */
    private static <T> T await(FutureTask<T> result, long nanos) {
        long start = System.nanoTime();
        boolean interrupted = false;
        boolean onUi = Looper.myLooper() == Looper.getMainLooper();
        try {
            for (;;) {
                try {
                    if (onUi) {
                        FutureTask<?> command;
                        while ((command = uiCommands.poll()) != null)
                            runUi(command);
                        return result.get(1, TimeUnit.MILLISECONDS);
                    }
                    return result.get(nanos, TimeUnit.NANOSECONDS);
                } catch (TimeoutException waiting) {
                    if (System.nanoTime() - start >= nanos)
                        return null;
                } catch (InterruptedException error) {
                    interrupted = true;
                } catch (ExecutionException error) {
                    Throwable cause = error.getCause();
                    if (cause instanceof RuntimeException)
                        throw (RuntimeException) cause;
                    if (cause instanceof Error)
                        throw (Error) cause;
                    throw new IllegalStateException(cause);
                }
            }
        } finally {
            if (interrupted)
                Thread.currentThread().interrupt();
        }
    }

    /** Deep recursion needs more than the 1 MB of an ordinary thread. Only pages in use
     *  take memory. */
    private static final long STACK_BYTES = 8L << 20;

    private final FutureTask<Looper> started = new FutureTask<>(() -> {
        Looper.prepare();
        return Looper.myLooper();
    });
    private final Thread thread = new Thread(null, () -> {
        started.run();
        Looper.loop();
    }, "zx-runtime", STACK_BYTES);
    private final Handler handler;
    private final Semaphore slots = new Semaphore(128);

    ZxRuntimeThread() {
        thread.start();
        handler = new Handler(await(started));
    }

    boolean isOwner() {
        return Looper.myLooper() == handler.getLooper();
    }

    void post(Runnable command) {
        if (!slots.tryAcquire())
            throw new IllegalStateException("ZX runtime command queue is full");
        if (!handler.post(() -> {
                try {
                    command.run();
                } finally {
                    slots.release();
                }
            })) {
            slots.release();
            throw new IllegalStateException("ZX runtime command queue is closed");
        }
    }

    void callWithin(Runnable command, long millis) {
        FutureTask<Void> result = new FutureTask<>(command, null);
        AtomicBoolean left = new AtomicBoolean();
        post(() -> {
            result.run();
            // Nobody waits any more, so its error ends this thread instead.
            if (left.get())
                await(result);
        });
        await(result, TimeUnit.MILLISECONDS.toNanos(millis));
        left.set(!result.isDone());
    }

    <T> T call(Callable<T> command) {
        if (isOwner()) {
            try {
                return command.call();
            } catch (RuntimeException | Error error) {
                throw error;
            } catch (Exception error) {
                throw new IllegalStateException(error);
            }
        }
        if (uiCommandDepth > 0 && Looper.myLooper() == Looper.getMainLooper())
            throw new IllegalStateException(
                "A UI command called the ZX runtime that is waiting for it");
        FutureTask<T> result = new FutureTask<>(command);
        post(result);
        return await(result);
    }

    void close() {
        if (isOwner())
            throw new IllegalStateException("ZX runtime cannot join itself");
        handler.getLooper().quitSafely();
        boolean onUi = Looper.myLooper() == Looper.getMainLooper();
        boolean interrupted = false;
        while (thread.isAlive()) {
            if (onUi) {
                FutureTask<?> command;
                while ((command = uiCommands.poll()) != null)
                    runUi(command);
            }
            try {
                thread.join(onUi ? 1 : 0);
            } catch (InterruptedException error) {
                interrupted = true;
            }
        }
        if (interrupted)
            Thread.currentThread().interrupt();
    }
}
