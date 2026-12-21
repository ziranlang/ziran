#!/usr/bin/env python3
"""Reproduce hidden-session queue races in unchanged production Java methods.

No device, APK, app source, sleeps or playback service is involved. Only the
Handler, runtime dispatcher, native frame and visibility boundaries are modeled.
Unlike background-playback.py, the UI and runtime queues drain independently.
Deadline inputs model requested runtime work, not Android or the async executor.
"""
import argparse
import os
from pathlib import Path
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
BASELINE = "51b82df35b77441e0b31c4bd94669bc9106007b2"

HARNESS = r"""
package com.ziran.app;
import java.util.ArrayDeque;

public final class BackgroundRaceTest {
    boolean started = true, stopped = true, playbackEnabled = true, resumed;
    boolean playbackFrameQueued, playbackVisibilityRequested;
    int playbackVisibility = -1, frames, visibilityEvents;
    double lastFrameTime = -1;
    long frameDeadline;
    final FakeHandler playbackHandler = new FakeHandler();
    static final class VisibleFrames {
        int wakes;
        void wake() { wakes++; }
    }
    static final class FakeView {
        final VisibleFrames frames = new VisibleFrames();
    }
    final FakeView view = new FakeView();
    CLOCK_FIELD
    final ArrayDeque<Runnable> ui = new ArrayDeque<>();
    final Runnable playbackFrame = this::dispatchPlaybackFrame;

    static final class SystemClock {
        static long now = 1000;
        static long uptimeMillis() { return now; }
    }
    static final class CheckedRuntime {
        static final ArrayDeque<Runnable> commands = new ArrayDeque<>();
        static void post(Runnable command) { commands.add(command); }
        static void deliver() { commands.remove().run(); }
        static <T> T uiCall(java.util.concurrent.Callable<T> command) {
            try { return command.call(); } catch (Exception e) { throw new RuntimeException(e); }
        }
    }
    static final class Looper {
        static final Object MAIN = new Object();
        static Object myLooper() { return MAIN; }
        static Object getMainLooper() { return MAIN; }
    }
    static final class SessionPlaybackService {
        static boolean accepted = true;
        static boolean configure(Object activity, boolean enabled, String status) { return accepted; }
    }
    static final class Pending {
        final Runnable command;
        final long due;
        Pending(Runnable command, long due) { this.command = command; this.due = due; }
    }
    static final class FakeHandler {
        final ArrayDeque<Pending> pending = new ArrayDeque<>();
        void post(Runnable command) { postAtTime(command, SystemClock.now); }
        void postDelayed(Runnable command, long delay) {
            postAtTime(command, SystemClock.now + delay);
        }
        void postAtTime(Runnable command, long due) {
            pending.add(new Pending(command, due));
        }
        void removeCallbacks(Runnable command) {
            pending.removeIf(p -> p.command == command);
        }
        void deliver() {
            Pending p = pending.remove();
            SystemClock.now = Math.max(SystemClock.now, p.due);
            p.command.run();
        }
    }
    void advanceFrame(double time) { frames++; lastFrameTime = time; }
    void runOnUiThread(Runnable command) { ui.add(command); }
    void nativePlaybackVisibility(boolean visible, double time) { visibilityEvents++; }
    void requestPlaybackNotification() {}
    int runtimeFrameDeadline() {
        return frameDeadline < 0 ? -1 : (int)Math.max(0, frameDeadline - SystemClock.now);
    }
    int runtimeFrameDelay(int unchanged) { return runtimeFrameDeadline(); }

    PRODUCTION

    void queueHiddenTick() {
        updatePlaybackFrame();
        playbackHandler.deliver();
        check(CheckedRuntime.commands.size() == 1, "one runtime command dispatched");
    }
    void completeHiddenTick() {
        CheckedRuntime.deliver();
        while (!ui.isEmpty()) ui.remove().run();
    }
    static void check(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }
    static void scenario(String name) {
        CheckedRuntime.commands.clear();
        SessionPlaybackService.accepted = true;
        SystemClock.now = 1000;
        BackgroundRaceTest t = new BackgroundRaceTest();
        if (name.equals("steady")) {
            for (int i = 0; i < 200; i++) {
                if (i == 0) t.updatePlaybackFrame();
                check(t.playbackHandler.pending.size() == 1, "one Handler tick");
                t.playbackHandler.deliver();
                t.completeHiddenTick();
                check(t.frames == i + 1, "requested practice remains active");
            }
            return;
        }
        t.queueHiddenTick();
        switch (name) {
        case "ended":
            t.playbackEnabled = false;
            t.updatePlaybackFrame();
            t.completeHiddenTick();
            check(t.frames == 0, "queued hidden tick advanced an ended session");
            break;
        case "detached":
            t.started = false;
            t.updatePlaybackFrame();
            t.completeHiddenTick();
            check(t.frames == 0, "queued hidden tick entered a detached runtime");
            break;
        case "restored":
            t.stopped = false;
            t.updatePlaybackFrame();
            t.completeHiddenTick();
            check(t.frames == 0,
                "queued hidden tick advanced after the foreground clock resumed");
            break;
        case "restarted":
            t.playbackEnabled = false;
            t.updatePlaybackFrame();
            t.playbackEnabled = true;
            t.updatePlaybackFrame();
            t.completeHiddenTick();
            check(t.frames == 0, "old queued tick advanced a newly requested session");
            break;
        case "inflight":
            // Repeated configure/status updates may occur before runtime work
            // returns to the UI. They must not arm a second hidden tick.
            t.updatePlaybackFrame();
            check(t.playbackHandler.pending.isEmpty(),
                "another Handler tick armed while runtime frame is outstanding");
            break;
        case "timestamp":
            SystemClock.now += 200;
            t.completeHiddenTick();
            check(t.lastFrameTime == SystemClock.now,
                "frame used pre-rendezvous timestamp " + t.lastFrameTime
                + " at execution time " + SystemClock.now);
            break;
        case "deadline":
            // A native frame leaves an async/media deadline ten ms away.
            // Its delay API is provided above, as in frame-scheduling.py.
            t.frameDeadline = SystemClock.now + 10;
            t.completeHiddenTick();
            check(!t.playbackHandler.pending.isEmpty()
                && t.playbackHandler.pending.peek().due <= t.frameDeadline,
                "50ms rearm missed requested 10ms runtime deadline");
            break;
        case "visibility":
            t.playbackVisibilityRequested = true;
            t.updatePlaybackVisibility();
            t.updatePlaybackVisibility();
            t.stopped = false;
            t.updatePlaybackVisibility();
            check(t.visibilityEvents == 2, "visibility transitions remain delivered");
            break;
        case "native-wake":
            t.frameDeadline = -1;
            t.completeHiddenTick();
            check(t.playbackHandler.pending.isEmpty(), "no callbacks or tasks means sleep");
            t.scheduleServiceFrame();
            while (!t.ui.isEmpty()) t.ui.remove().run();
            check(t.view.frames.wakes == 1, "visible scheduler still receives native readiness");
            check(t.playbackHandler.pending.size() == 1, "native readiness wakes hidden scheduler");
            t.playbackHandler.deliver();
            t.completeHiddenTick();
            check(t.frames == 2 && t.playbackHandler.pending.isEmpty(), "native work runs then sleeps");
            t.playbackEnabled = false;
            t.updatePlaybackFrame();
            t.scheduleServiceFrame();
            while (!t.ui.isEmpty()) t.ui.remove().run();
            check(t.playbackHandler.pending.isEmpty(), "native readiness cannot restart ended playback");
            break;
        case "configure-wake":
            t.frameDeadline = -1;
            t.completeHiddenTick();
            check(t.playbackHandler.pending.isEmpty(), "clock sleeps before explicit request");
            t.playbackVisibilityRequested = true;
            check(t.configureBackgroundPlayback(true, "Requested"), "accepted explicit request");
            check(t.playbackHandler.pending.size() == 1, "explicit request wakes sleeping clock");
            t.playbackHandler.deliver();
            check(t.configureBackgroundPlayback(true, "Updated status"), "in-flight status accepted");
            check(t.playbackHandler.pending.isEmpty(), "configuration cannot duplicate in-flight work");
            SessionPlaybackService.accepted = false;
            check(!t.configureBackgroundPlayback(true, "Refused"), "refusal propagated");
            t.completeHiddenTick();
            check(t.frames == 1 && !t.playbackEnabled && t.playbackHandler.pending.isEmpty(),
                "refused request cancels stale frame and never bypasses service policy");
            break;
        default: throw new AssertionError(name);
        }
    }
    public static void main(String[] args) {
        int failures = 0;
        for (String name : args) {
            try {
                scenario(name);
                java.lang.System.out.println("PASS " + name);
            } catch (AssertionError error) {
                failures++;
                java.lang.System.err.println("FAIL " + name + ": " + error.getMessage());
            }
        }
        if (failures != 0) throw new AssertionError(failures + " background regressions");
    }
}
"""

CASES = ("steady", "ended", "detached", "restored", "restarted", "inflight", "timestamp", "deadline", "visibility", "native-wake", "configure-wake")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--case", choices=CASES, action="append")
    parser.add_argument("--baseline", action="store_true", help="expect the pinned pre-fix methods to fail")
    args = parser.parse_args()
    existing = runpy.run_path(str(ROOT / "tests/android/background-playback.py"))
    source = existing["ACTIVITY"].read_text()
    if args.baseline:
        source = subprocess.run([
            "git", "show", BASELINE + ":android/java/com/ziran/app/ZxActivity.java"
        ], cwd=ROOT, check=True, text=True, capture_output=True, timeout=10).stdout
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        java = work / "BackgroundRaceTest.java"
        production = existing["methods"](source) + "\n" + "\n".join(
            existing["method"](source, name)
            for name in ("scheduleServiceFrame", "configureBackgroundPlayback")
        )
        java.write_text(HARNESS.replace("    PRODUCTION", production)
                        .replace("CLOCK_FIELD", existing["clock_field"](source)))
        subprocess.run(["javac", "-d", str(work), str(java),
                        str(ROOT / "android/java/com/ziran/app/ZxPlaybackFrames.java")], check=True, timeout=30)
        result = subprocess.run(
            ["java", "-Xmx64m", "-cp", str(work), "com.ziran.app.BackgroundRaceTest", *(args.case or CASES)],
            check=False, timeout=10,
        )
        raise SystemExit(result.returncode)


if __name__ == "__main__":
    main()
