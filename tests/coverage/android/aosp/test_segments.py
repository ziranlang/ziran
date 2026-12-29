from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import segments
import text_utils as zx
import value_classes as values


class PrescribedSegments(unittest.TestCase):
    def test_android_reference(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probe = values.build(root, segments.generate)['probes']['Boundaries']
            self.assertEqual(len(probe['ids']), 5)
            self.assertEqual(probe['output'].splitlines()[0], '14/15')
            for profile in ('android-37.0', 'android-37.0-source'):
                with self.subTest(profile=profile):
                    image = zx.compile_image(root, root / 'Boundaries.java', profile)
                    self.assertEqual(zx.run_image(image).decode(), probe['output'])

            # Exercise superclass dispatch, all offsets around contiguous and
            # separated segments, and validation outside the straight-line probe.
            caller = root / 'BoundaryEdges.java'
            caller.write_text('''import android.text.SegmentFinder;
import android.text.SegmentFinder.*;
public class BoundaryEdges {
    static void query(SegmentFinder f, int i) {
        System.out.println(f.previousStartBoundary(i) + "/" + f.previousEndBoundary(i) + "/" +
                           f.nextStartBoundary(i) + "/" + f.nextEndBoundary(i));
    }
    static void check(int[] a) {
        SegmentFinder.PrescribedSegmentFinder f = new SegmentFinder.PrescribedSegmentFinder(a);
        for (int i = -3; i <= 24; i++) query(f, i);
        query(f, -2147483648);
        query(f, 2147483647);
    }
    static void invalid(int[] a) {
        try { new PrescribedSegmentFinder(a); System.out.println("accepted"); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }
    }
    public static void main(String[] args) {
        check(new int[]{});
        check(new int[]{0,1});
        check(new int[]{-4,-2,0,2,2,4,4,6,6,8,10,20});
        check(new int[]{-2147483648,0,1,2147483647});
        android.text.SegmentFinder.PrescribedSegmentFinder p =
            new android.text.SegmentFinder.PrescribedSegmentFinder(new int[]{3,6});
        SegmentFinder base = p;
        System.out.println(base instanceof SegmentFinder);
        System.out.println(base instanceof PrescribedSegmentFinder);
        System.out.println(base.nextEndBoundary(6) == SegmentFinder.DONE);
        invalid(new int[]{1,2,3});
        invalid(new int[]{5,5});
        invalid(new int[]{5,4});
        invalid(new int[]{0,6,5,7});
        invalid(new int[]{3,4,1,2});
        try { new PrescribedSegmentFinder(null); System.out.println("accepted"); }
        catch (NullPointerException e) { System.out.println("null array"); }
    }
}''')
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem],
                                               text=True, timeout=20)
            self.assertEqual(expected.splitlines()[-9:], ['true'] * 3 + ['the length of segments must be even'] +
                             ["the segment range can't be empty"] * 2 + ["segments can't overlap"] * 2 + ['null array'])
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)).decode(), expected)

    def test_package_wildcard(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'SegmentScope.java'
            caller.write_text('''import android.text.*;
public class SegmentScope { public static void main(String[] args) {
    SegmentFinder.PrescribedSegmentFinder p = new SegmentFinder.PrescribedSegmentFinder(new int[]{3,5});
    SegmentFinder f = p;
    System.out.println(f.nextStartBoundary(2));
    System.out.println(f.nextEndBoundary(5) == SegmentFinder.DONE);
}}''')
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), b'3\ntrue\n')
            caller.write_text('''import android.text.*;
class SegmentFinder { int value() { return 42; } }
public class SegmentScope { public static void main(String[] args) {
    System.out.println(new SegmentFinder().value());
}}''')
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), b'42\n')

    def test_invalid_signatures(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'BadBoundary.java'
            for expr in ['new PrescribedSegmentFinder()', 'new PrescribedSegmentFinder(3)',
                         'new PrescribedSegmentFinder(new int[]{1,2}, 3)',
                         'new PrescribedSegmentFinder(new int[]{}).nextEndBoundary()']:
                caller.write_text('import android.text.SegmentFinder.PrescribedSegmentFinder; '
                                  'public class BadBoundary { public static void main(String[] args) { ' + expr + '; }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)
