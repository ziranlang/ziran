#!/usr/bin/env python3
"""Exercise the Android host's Gesture with sparse and coalesced touch samples."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ACTIVITY = ROOT / 'android/java/com/ziran/app/ZxActivity.java'

HARNESS = r'''
public final class DragTest {
    static class MotionEvent {
        static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3, TOOL_TYPE_FINGER = 1;
        long duration;
        float x, y;
        float[] history = new float[0];
        int getHistorySize() { return history.length / 2; }
        float getHistoricalX(int i) { return history[2*i]; }
        float getHistoricalY(int i) { return history[2*i+1]; }
        long getEventTime() { return 1000 + duration; }
        long getDownTime() { return 1000; }
        float getX() { return x; }
        float getY() { return y; }
    }
    static class VelocityTracker {
        static float measured;
        static VelocityTracker obtain() { return new VelocityTracker(); }
        void addMovement(MotionEvent event) {}
        void computeCurrentVelocity(int units, int limit) {}
        float getXVelocity() { return 0; }
        float getYVelocity() { return measured; }
        void recycle() {}
    }
    VelocityTracker velocity;
    float pressX = 100, pressY = 200;
    final int touchSlop = 8, fastestFling = 8000;
    final Gesture gesture = new Gesture();
    int dx, dy, taps, ends;
    boolean capture, allowYield, gliding, menu;
    int cancels;
    boolean runtimePanTouch(int x, int y, int finger, float tx, float ty) {
        if (finger != 1 || tx != x * 2 || ty != y * 2)
            throw new AssertionError("missing physical finger position on press");
        return gliding;
    }
    int runtimePointer(int kind, int x, int y, int modifiers, int tool) {
        if (kind == 3) cancels++;
        return capture ? 1 : 0;
    }
    boolean runtimeTouchMenu(int x, int y) { return menu; }
    boolean runtimePointerYield(int x, int y, int xDelta, int yDelta) { return allowYield; }
    void runtimePan(int x, int y, int finger, float tx, float ty) { dx += x; dy += y; }
    void runtimePanEnd(float x, float y, int slowest, float density) { ends++; }
    void runtimeTap(int x, int y, int modifiers) { taps++; }
    boolean runtimeTextHold(int x, int y) { return false; }
    void runtimeTextPull(int x, int y) {}
    void runtimeContacts(int action, int changed, int count, float[] contacts, int modifiers) {}
    void post(Runnable run) { run.run(); }
    void begin() {}
    void busy() {}
    void rest() {}
    int finished;
    void finishTap() { finished++; }
    void wake() {}
    void request(boolean now) {}
    DragTest frames = this, selection = this;

    PRODUCTION

    // Coordinates are display pixels. Two pixels make one logical unit.
    void sample(int action, int x, int y, float[] firstOutside) {
        gesture.touch(1, action, x/2, y/2, 0, 1, 0, new float[3], x, y, 2,
                      firstOutside, new float[2], 10);
    }
    void check(int x, int y, int clicks, int finishes) {
        if (dx != x || dy != y || taps != clicks || ends != finishes)
            throw new AssertionError("pan " + dx + "," + dy + " taps " + taps + " ends " + ends);
    }
    void swipe(long duration, int dx, int dy, int intermediate, float measured, float vx, float vy) {
        MotionEvent e = new MotionEvent();
        e.x = pressX;
        e.y = pressY;
        VelocityTracker.measured = measured;
        speed(e, 0);
        if (intermediate != 0) speed(e, intermediate);
        e.x += dx;
        e.y += dy;
        e.duration = duration;
        float[] v = speed(e, 1);
        if (v[0] != vx || v[1] != vy || velocity != null)
            throw new AssertionError("release " + v[0] + "," + v[1]);
    }
    void partialSwipe(int prior, int lift, float expected) {
        MotionEvent e = new MotionEvent();
        e.x = pressX;
        e.y = pressY;
        VelocityTracker.measured = 0;
        speed(e, 0);
        e.duration = 12;
        e.y += prior;
        speed(e, 2);
        e.duration = 60;
        e.y = pressY + lift;
        float[] v = speed(e, 1);
        if (v[0] != 0 || v[1] != expected) throw new AssertionError("partial swipe " + v[1]);
    }
    void stoppedDrag(boolean historical) {
        MotionEvent e = new MotionEvent();
        e.x = pressX;
        e.y = pressY;
        VelocityTracker.measured = 0;
        speed(e, 0);
        e.duration = 20;
        if (historical) e.history = new float[]{pressX, pressY - 60};
        else e.y -= 60;
        speed(e, 2);
        e.history = new float[0];
        e.y = pressY - 60;
        e.duration = 95;
        float[] v = speed(e, 1);
        if (v[0] != 0 || v[1] != 0) throw new AssertionError("fling after stop");
    }
    public static void main(String[] args) {
        DragTest sparse = new DragTest();
        sparse.swipe(50, 100, -200, 0, 0, 2000, -4000);
        sparse.swipe(45, 0, -900, 0, 0, 0, -8000);
        sparse.swipe(50, 0, -200, 0, -500, 0, -500);
        // A stationary move supplies no release velocity before a distant lift.
        sparse.swipe(50, 0, -200, 2, 0, 0, -4000);
        sparse.swipe(50, 0, -200, 2, -570, 0, -570);
        sparse.swipe(50, 4, -8, 2, 0, 0, 0);
        sparse.partialSwipe(-100, -810, -8000);
        sparse.partialSwipe(-100, -105, 0);
        sparse.partialSwipe(100, -810, 0);
        sparse.stoppedDrag(false);
        sparse.stoppedDrag(true);
        sparse.swipe(50, 0, -200, 5, 0, 0, 0);
        sparse.swipe(50, 8, -8, 0, 0, 0, 0);
        sparse.swipe(0, 0, -200, 0, 0, 0, 0);
        sparse.swipe(300, 0, -200, 0, 0, 0, 0);
        DragTest lift = new DragTest();
        lift.sample(0, 100, 200, null);
        lift.sample(1, 100, 32, new float[]{100, 32});
        lift.check(0, 80, 0, 1);

        // The threshold is crossed diagonally. Sample frequency must not change distance.
        for (boolean coalesced : new boolean[]{false, true}) {
            DragTest d = new DragTest();
            d.capture = d.allowYield = true;
            d.sample(0, 100, 200, null);
            float[] crossing = {120, 160};
            if (!coalesced) d.sample(2, 120, 160, crossing);
            d.sample(2, 141, 118, crossing);
            d.sample(1, 144, 112, crossing);
            d.check(-20, 40, 0, 1);
        }
        DragTest tap = new DragTest();
        tap.sample(0, 100, 200, null);
        tap.sample(1, 108, 192, null);
        tap.check(0, 0, 1, 0);
        DragTest held = new DragTest();
        held.capture = true;
        held.sample(0, 100, 200, null);
        held.sample(1, 20, 200, new float[]{20, 200});
        held.check(0, 0, 0, 0);
        DragTest glide = new DragTest();
        glide.gliding = true;
        glide.sample(0, 100, 200, null);
        glide.sample(1, 20, 200, new float[]{20, 200});
        glide.check(40, 0, 0, 1);
        DragTest button = new DragTest();
        button.capture = true;
        button.sample(0, 100, 200, null);
        button.sample(1, 100, 200, null);
        if (tap.finished != 1 || button.finished != 1 || lift.finished != 0
            || held.finished != 0 || glide.finished != 0)
            throw new AssertionError("only taps can advance the scheduled frame");
        for (boolean captured : new boolean[]{false, true}) {
            DragTest menu = new DragTest();
            menu.menu = true;
            menu.capture = captured;
            menu.sample(0, 100, 200, null);
            menu.gesture.hold(50, 100);
            menu.sample(2, 100, 260, new float[]{100, 260});
            menu.sample(1, 100, 260, new float[]{100, 260});
            menu.check(0, 0, 0, 0);
            menu.menu = false;
            menu.sample(0, 100, 200, null);
            menu.gesture.hold(50, 100);
            menu.sample(1, 100, 200, null);
            menu.check(0, 0, captured ? 0 : 1, 0);
            if (menu.cancels != 1) throw new AssertionError("a menu cancels its press once");
        }
        System.out.println("PASS Android Gesture drag distances, taps, capture, glide and long-press menus");
    }
}
'''


def main():
    source = ACTIVITY.read_text()
    start = source.index('        private final class Gesture {')
    end = source.index('        private final Gesture gesture =', start)
    with tempfile.TemporaryDirectory() as directory:
        java = Path(directory) / 'DragTest.java'
        speed_start = source.index('        private float furthestX, furthestY;')
        speed_end = source.index('        private final int touchSlop', speed_start)
        java.write_text(HARNESS.replace('    PRODUCTION', source[start:end] + source[speed_start:speed_end]))
        subprocess.run(['javac', str(java)], check=True, timeout=30)
        subprocess.run(['java', '-Xmx64m', '-cp', directory, 'DragTest'], check=True, timeout=10)


if __name__ == '__main__':
    main()
