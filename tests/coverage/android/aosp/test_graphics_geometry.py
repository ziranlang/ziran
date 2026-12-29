from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import graphics_geometry as graphics
import text_utils as zx
import value_classes as values


class GraphicsGeometry(unittest.TestCase):
    def test_pinned_geometry(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, graphics.generate)['probes']
            self.assertEqual([len(probe['ids']) for probe in probes.values()], [13, 41, 15])
            self.assertEqual(probes['GraphicsRect']['output'].splitlines()[20:23], [
                'false/Rect(-3, -12 - 12, 10)', 'true/Rect(-3, -9 - 5, 8)', 'true/Rect(1, -9 - 5, 8)'])
            for name, probe in probes.items():
                for profile in ('android-37.0', 'android-37.0-source'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, root / (name + '.java'), profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])

            # Identity, malformed input and exceptions require branches in main.
            # Compare separately with the same source classes, with no added IDs.
            caller = root / 'GeometryEdges.java'
            caller.write_text('''import android.graphics.Rect;
import android.graphics.Insets;
import static android.graphics.Insets.*;
public class GeometryEdges { public static void main(String[] args) {
    android.graphics.Point p = new android.graphics.Point(-4, 9);
    System.out.println(p.equals(-4, 9));
    Rect r = new Rect(null);
    System.out.println(r.isEmpty());
    System.out.println(of(r) == NONE);
    System.out.println(Insets.of(null) == NONE);
    Insets a = of(2, -4, 0, 9);
    System.out.println(subtract(a,a) == NONE);
    System.out.println(Rect.unflattenFromString(null) == null);
    System.out.println(Rect.unflattenFromString("+1 2 3 4") == null);
    System.out.println(Rect.unflattenFromString("1  2 3 4") == null);
    System.out.println(Rect.unflattenFromString("2147483648 0 - 3") == null);
    System.out.println(Rect.unflattenFromString("-0 -2147483648 03 2147483647").flattenToString());
    try { Rect.unflattenFromString("2147483648 0 1 3"); System.out.println(false); }
    catch (NumberFormatException e) { System.out.println(true); }
    try { new android.graphics.Point(null); System.out.println(false); }
    catch (NullPointerException e) { System.out.println(true); }
}}''')
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem], timeout=20)
            self.assertEqual(expected, b'true\n' * 9 + b'0 -2147483648 3 2147483647\ntrue\ntrue\n')
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), expected)

    def test_live_geometry_callback(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'Bounds.java'
            caller.write_text('''import android.graphics.Rect;
import android.widget.AbsListView.SelectionBoundsAdjuster;
public class Bounds implements SelectionBoundsAdjuster {
    public void adjustListItemSelectionBounds(Rect bounds) {
        if (bounds != null) bounds.inset(2, 3);
    }
    public static void main(String[] args) {
        SelectionBoundsAdjuster adjuster = new Bounds();
        adjuster.adjustListItemSelectionBounds(null);
        Rect r = new Rect(1, 2, 30, 40);
        adjuster.adjustListItemSelectionBounds(r);
        System.out.println(r.toShortString());
    }
}''')
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), b'[3,5][28,37]\n')

    def test_invalid_calls(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'InvalidGeometry.java'
            for stmt in ['new Rect(1,2)', 'new Point(1,2,3)', 'new Insets(1,2,3,4)', 'Insets.of(1,2)',
                         'Rect.intersects(new Rect())', 'r.inset(1,2,3)', 'r.union()', 'i.left = 9', 'i.right += 3']:
                caller.write_text('import android.graphics.*; public class InvalidGeometry { '
                                  'public static void main(String[] args) { Rect r = new Rect(); Insets i = Insets.NONE; '
                                  + stmt + '; }}')
                with self.subTest(stmt=stmt), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)
