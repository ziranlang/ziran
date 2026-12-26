#!/usr/bin/env python3
"""Run the production RuntimeFrames with a deterministic display/Handler clock.

Only Android/native boundaries are stubbed. Timestamps advance with display
vsync, callback execution cost and delayed-callback eligibility; no wall sleeps.
Runtime delay inputs model the shared runtime contract, not its implementation.
"""
from pathlib import Path
import os
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ACTIVITY = ROOT / "android/java/com/ziran/app/ZxActivity.java"


def runtime_frames(source):
    start = source.index("        final class RuntimeFrames implements")
    body = source.index("{", start)
    depth, end = 1, body + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


HARNESS = r"""
import java.util.ArrayList;
import java.util.Comparator;
import java.util.function.IntSupplier;

public final class FrameSchedulingTest {
    static final long MS = 1_000_000L;
    static final long START = 1003 * MS + 127_000;
    static long now, period, sequence;
    static final ArrayList<Event> events = new ArrayList<>();
    static final class Event {
        long due, order = sequence++;
        Object token;
        Runnable run;
        Event(long due, Object token, Runnable run) {
            this.due = due; this.token = token; this.run = run;
        }
    }
    static void enqueue(long due, Object token, Runnable run) {
        events.add(new Event(due, token, run));
    }
    static void remove(Object token) { events.removeIf(e -> e.token == token); }
    static long vsyncAfter(long time) { return (time / period + 1) * period; }
    static void until(long end) {
        int guard = 0;
        while (!events.isEmpty()) {
            events.sort(Comparator.comparingLong((Event e) -> e.due)
                .thenComparingLong(e -> e.order));
            Event next = events.get(0);
            if (Math.max(now, next.due) >= end) break;
            events.remove(0);
            now = Math.max(now, next.due);
            next.run.run();
            check(++guard < 100000, "bounded event loop");
        }
        now = Math.max(now, end);
    }
    static final class System {
        static long nanoTime() { return now; }
        static final java.io.PrintStream out = java.lang.System.out;
    }
    static final class Choreographer {
        interface FrameCallback { void doFrame(long time); }
        static Choreographer getInstance() { return new Choreographer(); }
        void postFrameCallback(FrameCallback callback) {
            long due = vsyncAfter(now);
            enqueue(due, callback, () -> callback.doFrame(due));
        }
        void postFrameCallbackDelayed(FrameCallback callback, long delay) {
            long due = vsyncAfter(now + delay * MS);
            enqueue(due, callback, () -> callback.doFrame(due));
        }
        void removeFrameCallback(FrameCallback callback) { remove(callback); }
    }
    static final class Looper { static Looper myLooper() { return new Looper(); } }
    static final class Handler {
        Handler(Looper ignored) {}
        void post(Runnable run) { enqueue(now, run, run); }
        void removeCallbacks(Runnable run) { remove(run); }
    }
    static final class Metrics { float density = 2; }
    static final class Resources { Metrics getDisplayMetrics() { return new Metrics(); } }
    static final class SceneViewport {
        static int extent(int size, float density) { return (int) (size / density); }
    }
    Resources getResources() { return new Resources(); }
    int gpuWidth = 1080, gpuHeight = 2400, textRevision;
    boolean started = true, playbackEnabled, pictureVisible;
    static final int ZX_UI_CHANGED = 1;
    static final int FRAME_PIXELS = 2;
    boolean touchWaiting;
    boolean runtimeTouchWaiting() { return touchWaiting; }
    int frames, captures, layouts, autofills, services, viewportCalls, nextChange;
    // Changes the runtime reports one frame at a time, ahead of the default.
    final ArrayList<Integer> planned = new ArrayList<>();
    long cost = 2 * MS, lastTime = -1, maxGap, expectedDeadline, maxLateness;
    long firstCapture = -1, frameStarted = -1;
    boolean jitter, timerUpdates;
    IntSupplier delay = () -> -1;
    IntSupplier deadline;
    int polls, proofs;
    final RuntimeFrames scheduler = new RuntimeFrames();
    void runtimeViewport(int width, int height, float density) {
        check(density == 2, "display density");
        check(width == 540 && height == 1200, "logical viewport");
        viewportCalls++;
    }
    int advanceFrame(double time) {
        long stamp = Math.round(time * MS);
        check(stamp > lastTime, "strictly advancing runtime timestamp");
        if (lastTime >= 0) maxGap = Math.max(maxGap, stamp - lastTime);
        if (expectedDeadline > 0)
            maxLateness = Math.max(maxLateness, stamp - expectedDeadline);
        lastTime = stamp;
        frameStarted = now;
        frames++; services++;
        now += jitter ? (new long[] {800_000, 3_700_000, 1_200_000, 2_300_000})[frames % 4]
                      : cost;
        int change = !planned.isEmpty() ? planned.remove(0)
            : timerUpdates ? FRAME_PIXELS : nextChange;
        nextChange = 0;
        return change;
    }
    int nativeGpuCapture(int width, int height) {
        if (firstCapture < 0) firstCapture = now;
        captures++; return -1;
    }
    int runtimeFrameDelay(int unchanged) { polls++; return delay.getAsInt(); }
    int runtimeFrameDeadline() {
        proofs++; return deadline == null ? delay.getAsInt() : deadline.getAsInt();
    }
    String[] runtimeInput() { return new String[0]; }
    void runOnUiThread(Runnable run) { run.run(); }
    void updateSystemBars(int background) {}
    void applyEditor(String[] input, int revision) { layouts++; }
    static final class Build { static final class VERSION { static final int SDK_INT = 33; } }
    int editorRevision;
    void runtimeFrameInterval(double milliseconds) {}
    String[] runtimeAutofill() { return new String[0]; }
    void notifySceneChanged(String[] fields) { autofills++; }
    void showSelection() {}

    PRODUCTION

    static void check(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }
    static FrameSchedulingTest fresh(int hz) {
        events.clear(); now = START; period = Math.round(1e9 / hz);
        return new FrameSchedulingTest();
    }
    void start() { scheduler.show(true, period); }
    static int measured(int hz, String mode, boolean baseline) {
        FrameSchedulingTest t = fresh(hz);
        t.jitter = true;
        t.playbackEnabled = true; t.pictureVisible = true;
        if (mode.equals("static")) {
            t.delay = () -> -1;
        } else if (mode.equals("paused")) {
            // A static callback's explicit future poll; no animation is due.
            t.delay = () -> 250;
        } else if (mode.equals("timer")) {
            t.timerUpdates = true;
            t.delay = () -> {
                long elapsed = t.lastTime - START;
                t.expectedDeadline = START + (elapsed / (1000 * MS) + 1) * 1000 * MS;
                return (int) Math.max(0, (t.expectedDeadline - now + MS - 1) / MS);
            };
        } else {
            // Unknown animation, narration, alarm or media work is due now.
            t.delay = () -> 0;
        }
        t.start(); until(START + 60_000 * MS);
        check(t.services == t.frames && t.viewportCalls == t.frames, "service and viewport per frame");
        check(t.captures == (t.timerUpdates ? t.frames : 0) && t.layouts == 0,
            "timer pixel updates capture; static samples do not repaint/layout");
        if (!baseline) {
            if (mode.equals("static")) check(t.frames == 1, "static PiP stops display work");
            else if (mode.equals("paused")) check(t.frames >= 225 && t.frames <= 240, "paced static PiP");
            else if (mode.equals("timer")) {
                check(t.frames == 60, "one initial sample plus 59 whole-second deadlines");
                check(t.maxLateness <= period + MS, "deadline within one vsync plus rounding");
            } else check(t.frames >= hz * 60 - 1, "display cadence retained");
        }
        System.out.printf("%s %3dHz %-9s frames=%d maxGap=%.3fms late=%.3fms%n",
            baseline ? "before" : "after ", hz, mode, t.frames,
            t.maxGap / 1e6, t.maxLateness / 1e6);
        return t.frames;
    }
    static void regressions(int hz) {
        FrameSchedulingTest t = fresh(hz);
        t.playbackEnabled = t.pictureVisible = true; t.delay = () -> 1000;
        t.start(); until(START + 100 * MS);
        check(t.frames == 1 && events.size() == 1, "one delayed callback");
        // Input interrupts the deadline, coalesces, and preserves layout request.
        long input = now; t.delay = () -> -1;
        t.scheduler.request(true); t.scheduler.request(false); t.scheduler.wake();
        check(events.size() == 1, "input cancels delay and coalesces");
        until(input + 2 * period);
        check(t.frames == 2 && t.lastTime - input <= period, "input on next display frame");
        check(t.captures == 1 && t.layouts == 1 && events.isEmpty(), "input captured once then idle");
        t.scheduler.show(false, period); t.scheduler.request(true);
        check(events.isEmpty(), "hidden foreground cannot schedule");
        // The independent background playback test exercises hidden service ticks.
        t.delay = () -> 0; t.scheduler.show(true, period);
        until(now + 3 * period);
        check(t.frames > 2 && events.size() == 1, "resumed session restarts");
        t.scheduler.stop(); check(events.isEmpty(), "stop removes callback");
        t.scheduler.doFrame(now); check(events.isEmpty(), "stale stopped callback stays stopped");

        t = fresh(hz); t.delay = () -> 20; t.playbackEnabled = true;
        t.start(); until(START + 10_000 * MS);
        check(t.frames >= 250 && t.maxGap <= 22 * MS + period, "runtime media/async cap honored");
        t.scheduler.stop();

        t = fresh(hz); t.playbackEnabled = true;
        final long alarm = START + 137 * MS;
        t.deadline = () -> now < alarm ? (int) ((alarm - now + MS - 1) / MS) : -1;
        t.start(); until(START + 500 * MS);
        check(t.frames == 2 && t.lastTime >= alarm && t.lastTime - alarm <= period + MS,
            "near-term narration/alarm deadline preempts whole-second timer");
        check(events.isEmpty(), "completed deadline does not keep ticking");

        t = fresh(hz); t.cost = 2 * period; t.delay = () -> 250;
        t.start(); until(START + 1000 * MS);
        check(t.frames <= 4 && t.frames >= 3, "overrun cannot bypass positive deadline");
        t.delay = () -> 0; t.scheduler.wake();
        until(now + 10 * period);
        check(events.size() == 1, "overrun catchup has one pending callback");
        t.scheduler.stop(); check(events.isEmpty(), "stop cancels Handler catchup");

        for (boolean pip : new boolean[] {false, true}) {
            t = fresh(hz);
            t.pictureVisible = pip; t.playbackEnabled = !pip;
            t.delay = () -> 250; t.deadline = () -> 0;
            t.start(); until(START + 2000 * MS);
            check(t.frames >= hz * 2 - 1 && t.polls == 0 && t.proofs == t.frames,
                "unknown visible animation ignores heuristic quiet polling");
            t.scheduler.stop();
        }
        t = fresh(hz); t.delay = () -> 250; t.deadline = () -> 0;
        t.start(); until(START + 2000 * MS);
        check(t.frames <= 8 && t.proofs == 0 && t.polls == t.frames,
            "nonplayer retains ordinary runtime delay contract");
        t.scheduler.stop();

        for (boolean changes : new boolean[] {false, true}) {
            t = fresh(hz); t.cost = 5 * MS;
            t.scheduler.launchPending = true;
            t.scheduler.request(true);
            t.nextChange = changes ? FRAME_PIXELS : 0;
            t.start(); until(START + 100 * MS);
            check(t.captures == 1 && t.firstCapture >= t.frameStarted + t.cost,
                "custom launch publishes one scene after the initial update");
            t.scheduler.request(true); t.nextChange = FRAME_PIXELS;
            until(now + 100 * MS);
            check(t.captures == 3 && t.layouts == 2, "later input keeps priority");
        }
        t = fresh(hz); t.scheduler.request(true); t.start();
        t.nextChange = FRAME_PIXELS; until(START + 100 * MS);
        check(t.captures == 2 && t.layouts == 1, "input and later pixel update both capture");

        // A press already has a display callback pending when the tap publishes.
        t = fresh(hz); t.delay = () -> 0; t.start(); until(START + 2 * MS);
        long release = now;
        t.scheduler.finishTap();
        check(events.size() == 1 && events.get(0).due > release,
            "a clean release preserves the animation clock");
        t.scheduler.request(true); t.scheduler.finishTap();
        t.delay = () -> -1;
        until(release + 2 * period);
        check(t.firstCapture == release && t.captures == 1 && t.layouts == 1,
            "a published tap should not wait for a pending display callback");
        check(t.frames == 2 && events.isEmpty(), "no duplicate tap callback");

        // Pixel snaps that follow input capture every frame, and the editor and
        // autofill wait for the final ZX_UI_CHANGED, which brings its own capture.
        t = fresh(hz); t.playbackEnabled = t.pictureVisible = true;
        t.delay = () -> 0; // the snaps keep the display cadence going
        t.scheduler.request(true);
        t.planned.addAll(java.util.Arrays.asList(
            FRAME_PIXELS, FRAME_PIXELS, FRAME_PIXELS, ZX_UI_CHANGED));
        t.start();
        until(START + 100 * MS);
        // Five captures: the input frame, the three snaps and the final change. Two
        // synchronizations: the input and the final change, never a pixel snap.
        check(t.captures == 5 && t.layouts == 2 && t.autofills == 2,
            "consecutive pixel snaps advance the GPU without editor sync; "
                + "the final UI change syncs the editor and autofill once");
        t.scheduler.stop(); check(events.isEmpty(), "stop removes the snap callback");
    }
    static void queuedRelease(int hz) {
        FrameSchedulingTest t = fresh(hz);
        t.cost = 99 * MS;
        t.touchWaiting = true;
        t.start();
        // A release is queued behind a callback that would run a slow poll.
        enqueue(now, t, () -> {
            check(t.frames == 0, "release precedes the slow poll");
            t.touchWaiting = false;
            t.scheduler.request(true);
        });
        until(START + 200 * MS);
        check(t.firstCapture == START && t.frames == 1 && t.layouts == 1,
            "one capture and one service pass after yielding to release");
        FrameSchedulingTest burst = fresh(hz);
        burst.touchWaiting = true;
        burst.start();
        until(START + 2 * period);
        check(burst.frames == 1, "a continuing burst cannot starve callbacks");
        FrameSchedulingTest ready = fresh(hz);
        ready.touchWaiting = true;
        ready.scheduler.request(true);
        ready.start();
        enqueue(now, ready, () -> check(ready.captures == 1,
            "already published input never waits behind another touch"));
        until(START + 2 * period);
    }
    static void inputBeforeDeferredWork(int hz) {
        for (boolean pixels : new boolean[] {false, true}) {
            FrameSchedulingTest t = fresh(hz);
            t.cost = 1664 * MS;
            t.playbackEnabled = t.pictureVisible = true;
            t.delay = () -> -1;
            // End/touch or an immediate IME edit already published its real scene.
            t.scheduler.request(true);
            t.nextChange = pixels ? FRAME_PIXELS : 0;
            t.start();
            until(START + 2 * period);
            check(t.firstCapture >= START && t.firstCapture <= t.frameStarted,
                "published input reaches GPU before deferred frame work");
            check(t.firstCapture - START <= period,
                "1664ms deferred frame cannot delay input submission");
            check(t.frames == 1 && t.services == 1 && t.layouts == 1,
                "input priority preserves service advancement and editor synchronization");
            check(t.captures == (pixels ? 2 : 1),
                "later animation pixels are also submitted; unchanged frame is not duplicated");
            t.scheduler.stop();
        }
    }
    public static void main(String[] args) {
        boolean baseline = args.length > 0;
        for (int hz : new int[] {60, 90, 120}) {
            for (String mode : new String[] {"static", "paused", "timer", "animation"})
                measured(hz, mode, baseline);
            if (!baseline) { queuedRelease(hz); inputBeforeDeferredWork(hz); regressions(hz); }
        }
        if (!baseline) System.out.println("PASS production Android RuntimeFrames scheduling");
    }
}
"""


def main():
    production = runtime_frames(ACTIVITY.read_text())
    assert "private native int runtimeFrameDeadline();" in ACTIVITY.read_text()
    old_gate = "delayed = delay > 0 && !playbackEnabled && !pictureVisible;"
    new_gate = "delayed = delay > 0;"
    assert new_gate in production, "Android must honor runtime deadlines"
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        java = work / "FrameSchedulingTest.java"
        for baseline in (True, False):
            body = production
            if baseline:
                body = body.replace(new_gate, old_gate)
                body, count = re.subn(
                    r"int delay = playbackEnabled \|\| pictureVisible\s*"
                    r"\? runtimeFrameDeadline\(\)\s*:\s*runtimeFrameDelay\(unchanged\);",
                    "int delay = runtimeFrameDelay(unchanged);", body)
                assert count == 1, "baseline must restore the original delay query"
            java.write_text(HARNESS.replace("    PRODUCTION", body))
            subprocess.run(["javac", "-d", str(work), str(java)], check=True, timeout=30)
            subprocess.run(["java", "-Xmx128m", "-cp", str(work),
                            "FrameSchedulingTest"] + (["--baseline"] if baseline else []),
                           check=True, timeout=10)


if __name__ == "__main__":
    main()
