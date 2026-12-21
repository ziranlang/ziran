#!/usr/bin/env python3
"""Exercise production Android playback scheduling without a device or APK."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ACTIVITY = ROOT / "android/java/com/ziran/app/ZxActivity.java"


def method(source, name):
    start = source.index("    private void " + name + "() {")
    body = source.index("{", start)
    depth = 1
    end = body + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


HARNESS = r"""
import java.util.ArrayDeque;

public final class BackgroundPlaybackTest {
    boolean started, stopped, playbackEnabled, playbackFrameQueued;
    boolean playbackVisibilityRequested;
    int playbackVisibility = -1, frames, visibilityEvents;
    double lastFrameTime;
    boolean lastVisible;
    final FakeHandler playbackHandler = new FakeHandler();
    final Runnable playbackFrame = this::dispatchPlaybackFrame;
    static final class SystemClock {
        static long time = 1000;
        static long uptimeMillis() { return time += 50; }
    }
    static final class CheckedRuntime {
        static final ArrayDeque<Runnable> commands = new ArrayDeque<>();
        static void post(Runnable command) { commands.add(command); }
        static void deliver() {
            while (!commands.isEmpty()) commands.remove().run();
        }
    }
    static final class FakeHandler {
        final ArrayDeque<Runnable> pending = new ArrayDeque<>();
        void postDelayed(Runnable command, long delay) {
            if (delay <= 0) throw new AssertionError("unpaced hidden loop");
            pending.add(command);
        }
        void removeCallbacks(Runnable command) { pending.removeIf(r -> r == command); }
        void deliver() { pending.remove().run(); }
    }
    void advanceFrame(double time) {
        check(time > lastFrameTime, "session receives advancing timestamps");
        lastFrameTime = time;
        frames++;
    }
    void runOnUiThread(Runnable command) { command.run(); }
    void nativePlaybackVisibility(boolean visible, double time) {
        visibilityEvents++;
        lastVisible = visible;
    }
    static void check(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }
    // Production methods inserted here, without rewriting their bodies.
    METHODS
    public static void main(String[] args) {
        BackgroundPlaybackTest test = new BackgroundPlaybackTest();
        test.started = test.playbackEnabled = true;
        test.updatePlaybackFrame();
        check(test.playbackHandler.pending.isEmpty(), "foreground has its display clock");
        test.stopped = true;
        test.updatePlaybackFrame();
        test.updatePlaybackFrame();
        check(test.playbackHandler.pending.size() == 1, "one hidden session tick");
        for (int tick = 0; tick < 200; tick++) {
            test.playbackHandler.deliver();
            check(test.playbackHandler.pending.isEmpty(), "wait for runtime before rearming");
            CheckedRuntime.deliver();
            check(test.frames == tick + 1, "hidden practice continues advancing");
            check(test.playbackHandler.pending.size() == 1, "session remains paced");
        }
        test.stopped = false;
        test.updatePlaybackFrame();
        check(test.playbackHandler.pending.isEmpty(), "foreground cancels extra clock");
        test.stopped = true;
        test.updatePlaybackFrame();
        check(test.playbackHandler.pending.size() == 1, "hiding again resumes session clock");
        test.playbackEnabled = false;
        test.updatePlaybackFrame();
        check(test.playbackHandler.pending.isEmpty(), "ended session stops idle ticking");
        test.dispatchPlaybackFrame();
        CheckedRuntime.deliver();
        check(test.frames == 200, "stale callback cannot advance an ended session");
        test.playbackVisibilityRequested = true;
        test.updatePlaybackVisibility();
        test.updatePlaybackVisibility();
        check(test.visibilityEvents == 1 && !test.lastVisible, "hidden visibility delivered once");
        test.stopped = false;
        test.updatePlaybackVisibility();
        check(test.visibilityEvents == 2 && test.lastVisible, "restore visibility delivered");
        test.playbackEnabled = test.stopped = true;
        test.updatePlaybackFrame();
        test.started = false;
        test.updatePlaybackFrame();
        check(test.playbackHandler.pending.isEmpty(), "detached runtime stops ticking");
        System.out.println("PASS production Android hidden-session scheduling: 200 ticks, restore, end and detach");
    }
}
"""


def main():
    source = ACTIVITY.read_text()
    methods = "\n".join(method(source, name) for name in (
        "updatePlaybackFrame", "dispatchPlaybackFrame", "updatePlaybackVisibility"
    ))
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        java = work / "BackgroundPlaybackTest.java"
        java.write_text(HARNESS.replace("    METHODS", methods))
        subprocess.run(["javac", "-d", str(work), str(java)], check=True, timeout=30)
        subprocess.run(["java", "-cp", str(work), "BackgroundPlaybackTest"], check=True, timeout=10)


if __name__ == "__main__":
    main()
