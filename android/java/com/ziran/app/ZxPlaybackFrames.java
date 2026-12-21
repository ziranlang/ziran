package com.ziran.app;

/** UI-owned scheduling for an explicitly requested hidden playback session. */
final class ZxPlaybackFrames {
    interface Host {
        long now();
        void postRuntime(Runnable command);
        void postUi(Runnable command);
        void postAtTime(Runnable command, long time);
        void remove(Runnable command);
        void frame(long time);
        int deadline();
    }

    // Unknown or already-ready work retains the existing hidden-frame cadence.
    private static final int CONTINUATION_MS = 50;
    private final Host host;
    // The runtime reads only this published cancellation token.
    private volatile long generation;
    private boolean active, inFlight, wakeRequested;
    private Runnable pending;

    ZxPlaybackFrames(Host host) {
        this.host = host;
    }

    // All entry points except the posted runtime command belong to the UI.
    void update(boolean needed) {
        if (active == needed) {
            return;
        }
        active = needed;
        generation++;
        if (pending != null) {
            host.remove(pending);
            pending = null;
        }
        inFlight = wakeRequested = false;
        if (active) {
            arm(host.now());
        }
    }

    // Native readiness can arrive while the scene's visible clock is stopped.
    void wake() {
        if (!active) {
            return;
        }
        if (inFlight) {
            wakeRequested = true;
            return;
        }
        if (pending != null) {
            host.remove(pending);
            pending = null;
        }
        arm(host.now());
    }

    private void arm(long due) {
        if (!active || pending != null || inFlight || due < 0) {
            return;
        }
        long token = generation;
        pending = () -> dispatch(token);
        host.postAtTime(pending, Math.max(host.now(), due));
    }

    private void dispatch(long token) {
        if (!active || token != generation) {
            return;
        }
        pending = null;
        inFlight = true;
        host.postRuntime(() -> {
            if (token != generation) {
                return;
            }
            host.frame(host.now());
            if (token != generation) {
                return;
            }
            long queriedAt = host.now();
            int delay = host.deadline();
            // Keep the absolute due time across the return trip through the UI.
            long due =
                delay < 0 ? -1 : queriedAt + (delay == 0 ? CONTINUATION_MS : delay);
            host.postUi(() -> complete(token, due));
        });
    }

    private void complete(long token, long due) {
        if (!active || token != generation) {
            return;
        }
        inFlight = false;
        if (wakeRequested) {
            wakeRequested = false;
            arm(host.now());
        } else {
            arm(due);
        }
    }
}
