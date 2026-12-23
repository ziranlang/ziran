"""Write curves.txt and stretch.txt: how Android's own OverScroller moves and how far its
EdgeEffect stretches contents, taken from the SDK's sources.

Run: python3 tests/ui/glide/record.py ANDROID-SDK/sources/android-36.1
The numbers of a line: density, friction, start, speed, least, most and over, then the
place every 16 ms until it rests. A line of stretch.txt is the length of the box and what
happens: p and a pull, r for letting go, a and the speed of a glide that runs into the
end, and f for a frame of 16 ms. After each of them the stretch follows, as the distance
and as what the picture gets.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
CASES = [(density, friction, *case) for density, friction in ((1.0, 0.015), (1.75, 0.015), (1.0, 0.1))
         for case in ((0, 500, 0, 2147483647, 390), (0, 2000, 0, 2147483647, 390),
                      (100, 8000, 0, 2147483647, 390), (5000, -3000, 0, 2147483647, 390),
                      (0, 60, 0, 2147483647, 390),
                      (300, -4000, 0, 9000, 0), (300, -4000, 0, 9000, 390),
                      (8000, 6000, 0, 9000, 390),
                      (250, 1500, 780, 780, 0), (250, -900, 0, 0, 390), (900, 700, 780, 780, 0),
                      (300, 480, 780, 780, 0), (800, -20, 780, 780, 0), (40, 3000, 0, 0, 0))]
HARNESS = '''
class SensorManager { static final float GRAVITY_EARTH = 9.80665f; }
class AnimationUtils { static long now; static long currentAnimationTimeMillis() { return now; } }
class Log { static void e(String tag, String text) { throw new RuntimeException(text); } }
public class Curves {
%s
  public static void main(String[] args) {
    for (String line : args) {
      String[] part = line.split(" ");
      AnimationUtils.now = 1000;
      SplineOverScroller s = new SplineOverScroller(Float.parseFloat(part[0]));
      s.setFriction(Float.parseFloat(part[1]));
      s.fling(Integer.parseInt(part[2]), Integer.parseInt(part[3]), Integer.parseInt(part[4]),
          Integer.parseInt(part[5]), Integer.parseInt(part[6]));
      StringBuilder out = new StringBuilder(line);
      while (!s.mFinished) {
        AnimationUtils.now += 16;
        if (!s.update() && !s.continueWhenFinished())
          s.finish();
        out.append(' ').append(s.mCurrentPosition);
      }
      System.out.println(out);
    }
  }
}
'''

STRETCHES = [(length, *steps) for length in (400, 1365) for steps in (
    ['p0.02'] * 12 + ['f', 'r'] + ['f'] * 60,
    ['a4000'] + ['f'] * 60, ['a300'] + ['f'] * 50, ['a20000'] + ['f'] * 60,
    ['p0.3', 'p-0.1', 'f', 'p-0.5', 'f', 'p0.1', 'a900'] + ['f'] * 50,
    ['p0.4', 'a-700'] + ['f'] * 50, ['p0.7', 'p0.7', 'f', 'r', 'f', 'f', 'f', 'p0', 'f', 'p-0.05', 'r'] + ['f'] * 60)]
STRETCH_HARNESS = '''
class AnimationUtils { static long now; static long currentAnimationTimeMillis() { return now; } }
class Bounds { float height() { return 1; } }
public class Stretches {
%s
  Bounds mBounds = new Bounds();
  int getCurrentEdgeEffectBehavior() { return TYPE_STRETCH; }
  public static void main(String[] args) {
    for (String line : args) {
      AnimationUtils.now = 1000;
      Stretches s = new Stretches();
      StringBuilder out = new StringBuilder();
      for (String step : line.split(" ")) {
        char what = step.charAt(0);
        String number = step.substring(1);
        if (s.mHeight == 0) {
          s.mHeight = Float.parseFloat(step);
          out.append(step);
          continue;
        }
        if (what == 'p') s.onPullDistance(Float.parseFloat(number), 0.5f);
        if (what == 'r') s.onRelease();
        if (what == 'a') s.onAbsorb(Integer.parseInt(number));
        if (what == 'f') {
          AnimationUtils.now += 16;
          if (s.mState == STATE_RECEDE) s.updateSpring();
          if (s.mState == STATE_RECEDE && s.mDistance == 0 && s.mVelocity == 0) s.mState = STATE_IDLE;
        }
        out.append(' ').append(step).append(' ').append(s.mDistance).append(' ')
            .append(s.dampStretchVector(Math.min(1f, s.mDistance)));
      }
      System.out.println(out);
    }
  }
}
'''


def stretch_class(source):
    """The part of EdgeEffect that computes, without drawing and resources."""
    source = re.sub(r'/\*.*?\*/', '', source, flags=re.S)
    source = re.sub(r'//.*|@\w+(\([^)]*\))?', '', source)
    parts = re.findall(r'^    private (?:static final )?(?:int|float|long|double)\s[^(){}]*?;$', source, re.M)
    for name in ('onPull', 'onPullDistance', 'onRelease', 'onAbsorb', 'finish', 'updateSpring', 'isAtEquilibrium',
                 'dampStretchVector'):
        parts += re.findall(r'^    (?:public|private) \w+ %s\([^)]*\) \{\n.*?^    \}\n' % name, source, re.M | re.S)
    return '\n'.join(parts)


def run(directory, name, code, lines):
    (Path(directory) / (name + '.java')).write_text(code)
    subprocess.run(['javac', '-nowarn', name + '.java'], cwd=directory, check=True)
    return subprocess.run(['java', name, *lines], cwd=directory, check=True, capture_output=True, text=True).stdout


def main():
    source = (Path(sys.argv[1]) / 'android/widget/OverScroller.java').read_text()
    body = source[source.index('static class SplineOverScroller'):].rstrip()
    body = re.sub(r'@UnsupportedAppUsage(\([^)]*\))?', '', body[:-1])
    body = body.replace('SplineOverScroller(Context context)', 'SplineOverScroller(float density)')
    body = body.replace('context.getResources().getDisplayMetrics().density', 'density')
    body = re.sub(r'mFlingFriction = Flags.*?;', '', body, flags=re.S)
    with tempfile.TemporaryDirectory(prefix='glide-') as directory:
        curves = run(directory, 'Curves', HARNESS % body, [' '.join(map(str, case)) for case in CASES])
        edge = stretch_class((Path(sys.argv[1]) / 'android/widget/EdgeEffect.java').read_text())
        stretches = run(directory, 'Stretches', STRETCH_HARNESS % edge,
                        [' '.join(map(str, case)) for case in STRETCHES])
    (HERE / 'curves.txt').write_text(curves)
    (HERE / 'stretch.txt').write_text(stretches)


main()
