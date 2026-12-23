"""Write curves.txt: how Android's own OverScroller moves, taken from the SDK's sources.

Run: python3 tests/ui/glide/record.py ANDROID-SDK/sources/android-36.1
The numbers of a line: density, friction, start, speed, least, most and over, then the
place every 16 ms until it rests.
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


def main():
    source = (Path(sys.argv[1]) / 'android/widget/OverScroller.java').read_text()
    body = source[source.index('static class SplineOverScroller'):].rstrip()
    body = re.sub(r'@UnsupportedAppUsage(\([^)]*\))?', '', body[:-1])
    body = body.replace('SplineOverScroller(Context context)', 'SplineOverScroller(float density)')
    body = body.replace('context.getResources().getDisplayMetrics().density', 'density')
    body = re.sub(r'mFlingFriction = Flags.*?;', '', body, flags=re.S)
    with tempfile.TemporaryDirectory(prefix='glide-') as directory:
        path = Path(directory) / 'Curves.java'
        path.write_text(HARNESS % body)
        subprocess.run(['javac', '-nowarn', path.name], cwd=directory, check=True)
        lines = [' '.join(map(str, case)) for case in CASES]
        output = subprocess.run(['java', 'Curves', *lines], cwd=directory, check=True,
                                capture_output=True, text=True).stdout
    (HERE / 'curves.txt').write_text(output)


main()
