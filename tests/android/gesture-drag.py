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
        static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3;
    }
    final int touchSlop = 8;
    final Gesture gesture = new Gesture();
    int dx, dy, taps, ends;
    boolean capture, allowYield, gliding;
    boolean runtimePanTouch(int x, int y) { return gliding; }
    int runtimePointer(int kind, int x, int y, int modifiers, int tool) { return capture ? 1 : 0; }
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
    public static void main(String[] args) {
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
        System.out.println("PASS Android Gesture drag distances, taps, capture and glide");
    }
}
'''


def main():
    source = ACTIVITY.read_text()
    start = source.index('        private final class Gesture {')
    end = source.index('        private final Gesture gesture =', start)
    with tempfile.TemporaryDirectory() as directory:
        java = Path(directory) / 'DragTest.java'
        java.write_text(HARNESS.replace('    PRODUCTION', source[start:end]))
        subprocess.run(['javac', str(java)], check=True, timeout=30)
        subprocess.run(['java', '-Xmx64m', '-cp', directory, 'DragTest'], check=True, timeout=10)


if __name__ == '__main__':
    main()
