#!/usr/bin/env python3
"""The program starts while Android prepares its window, whatever happens meanwhile.

Runs the production start and detach methods against separate UI and runtime
queues. No device, APK or app source is involved."""
import os
from pathlib import Path
import re
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r"""
package com.ziran.app;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;

public final class EarlyStartTest {
    static final class Bundle {}
    static final class SceneView {
        static final class RuntimeFrames { void stop() { log.add("frames stop"); } }
        final RuntimeFrames frames = new RuntimeFrames();
    }
    static final class SessionPlaybackService {
        static void configure(Object activity, boolean enabled, String status) {}
    }
    static final class CheckedRuntime {
        static final ArrayDeque<Runnable> commands = new ArrayDeque<>();
        static void attach(Object activity, Object image) { log.add("attach"); }
        static void detach(Object activity) { log.add("detach"); }
        static void post(Runnable command) { commands.add(command); }
        static void deliver() { while (!commands.isEmpty()) commands.remove().run(); }
        static <T> T call(java.util.concurrent.Callable<T> command) {
            deliver();
            try { return command.call(); } catch (Exception e) { throw new RuntimeException(e); }
        }
    }
    static final List<String> log = new ArrayList<>();
    final ArrayDeque<Runnable> ui = new ArrayDeque<>();
    final SceneView view = new SceneView();
    boolean starting, started, resumed = true, playbackEnabled;
    int launchResource() { return 17; }
    static final class StartPicture {
        StartPicture(Object activity) { throw new AssertionError("blocked launch layout"); }
    }
    StartPicture startPicture;
    void createView(int layout) {
        if (layout != 17) throw new AssertionError("missing launch layout");
        log.add("window");
    }
    void runtimeStart() { log.add("start"); }
    void runtimeStop() { log.add("stop"); }
    void nativePause() { log.add("pause"); }
    void requestFrame() { log.add("frame"); }
    void updateMotionScale() {}
    void updatePlaybackVisibility() {}
    void updatePlaybackFrame() {}
    void flushEditor() {}
    void releaseImages() {}
    void runOnUiThread(Runnable command) { ui.add(command); }
    void deliverUi() { while (!ui.isEmpty()) ui.remove().run(); }

    PRODUCTION

    static void expect(String name, String wanted) {
        String got = String.join(", ", log);
        if (!got.equals(wanted))
            throw new AssertionError(name + ": expected " + wanted + "; got " + got);
        java.lang.System.out.println("PASS " + name);
        log.clear();
    }
    static EarlyStartTest open() {
        EarlyStartTest t = new EarlyStartTest();
        t.openProgram(null);
        expect("the window does not wait for the program", "attach, window");
        return t;
    }
    public static void main(String[] args) {
        EarlyStartTest t = open();
        CheckedRuntime.deliver();
        t.deliverUi();
        expect("a finished start asks for a frame", "start, frame");
        t.detachRuntime();
        expect("closing stops the program", "frames stop, stop, detach");

        t = open();
        t.resumed = false;
        CheckedRuntime.deliver();
        t.deliverUi();
        expect("a program that starts in the background is paused", "start, frame, pause");
        t.detachRuntime();
        log.clear();

        t = open();
        t.detachRuntime();
        expect("closing waits for a running start", "start, frames stop, stop, detach");
        t.deliverUi();
        expect("a start that arrives after closing does nothing", "");
    }
}
"""


def main():
    method = runpy.run_path(str(ROOT / "tests/android/background-playback.py"))["method"]
    source = (ROOT / "android/java/com/ziran/app/ZxActivity.java").read_text()
    public = re.sub(r"^    void (openProgram|detachRuntime)\(", r"    public void \1(", source, flags=re.M)
    production = "\n".join(method(public, name)
                           for name in ("openProgram", "programStarted", "detachRuntime"))
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        java = Path(directory) / "EarlyStartTest.java"
        java.write_text(HARNESS.replace("    PRODUCTION", production))
        subprocess.run(["javac", "-d", directory, str(java)], check=True, timeout=60)
        subprocess.run(["java", "-Xmx64m", "-cp", directory, "com.ziran.app.EarlyStartTest"],
                       check=True, timeout=20)


if __name__ == "__main__":
    main()
