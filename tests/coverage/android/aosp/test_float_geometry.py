from hashlib import sha256
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import float_geometry as geometry
import summary
import text_utils as zx
import value_classes as values


class FloatGeometry(unittest.TestCase):
    def test_android_sources(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, geometry.generate)['probes']
            self.assertEqual([len(probe['ids']) for probe in probes.values()], [17, 39, 16])
            rows = []
            for name, probe in probes.items():
                path = root / (name + '.java')
                rows.append([name, probe['ids'], sha256(path.read_bytes()).hexdigest(), probe['output']])
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])
            self.assertEqual(sha256(summary.encode(rows)).hexdigest(), summary.SOURCE_FIXTURES['float_geometry'])

            caller = root / 'FloatEdges.java'
            caller.write_text(EDGES)
            classes = root / 'classes'
            jar = values.platform_jar()
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem],
                                               text=True, timeout=20)
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(name=caller.stem, profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, caller, profile)).decode(), expected)

    def test_invalid_calls(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'BadGeometry.java'
            for stmt in ['new PointF(1, 2, 3)', 'new RectF(1, 2)', 'new PointF(1.5, 2)', 'p.offset(2)',
                         'p.set(r)', 'PointF.length(1)', 'RectF.intersects(r)', 'r.inset(1,2,3,4)',
                         'r.round(p)', 'r.union()', 'r.contains(1,2,3)', 'r.exactCenterX()',
                         'new ColorMatrix(1,2,3,4)', 'new ColorMatrix(new int[20])', 'm.set(new double[20])',
                         'm.setRotate(1.5f, 2)', 'm.setRotate(0, 2.5)', 'm.setConcat(m)', 'm.setScale(1,2,3)',
                         'm.getArray(0)', 'm.setSaturation()', 'm.postConcat(r)', 'm.setYUV2RGB(1)']:
                caller.write_text('import android.graphics.*; public class BadGeometry { '
                                  'public static void main(String[] args) { RectF r = new RectF(); '
                                  'PointF p = new PointF(); ColorMatrix m = new ColorMatrix(); ' + stmt + '; }}')
                with self.subTest(stmt=stmt), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)


EDGES = '''import android.graphics.PointF;
import android.graphics.ColorMatrix;
import android.graphics.RectF;
import android.graphics.Rect;
import static android.graphics.PointF.length;
public class FloatEdges {
    public static void main(String[] args) {
        PointF p = new android.graphics.PointF(-0.0f, 1);
        PointF q = new PointF(0.0f, 1);
        System.out.println(p.equals(q) + "/" + p.equals(0, 1) + "/" + (p.hashCode() == q.hashCode()));
        p.x = Float.NaN; q.x = Float.NaN;
        System.out.println(p.equals(q) + "/" + p.equals(q.x, q.y) + "/" + p.hashCode());
        System.out.println(length(3, 4));
        Object obj = p;
        System.out.println((obj instanceof PointF) + "/" + (obj instanceof RectF));
        PointF missing = null;
        try { new PointF(missing); } catch (NullPointerException e) { System.out.println("point"); }
        RectF absent = null;
        RectF r = new RectF(absent);
        System.out.println(r.toString());
        try { r.set(absent); } catch (NullPointerException e) { System.out.println("rect"); }
        r.set(Float.NaN, 0, 1, 2);
        System.out.println(r.equals(r) + "/" + r.equals(new RectF(r)) + "/" + r.isEmpty());
        r.union(-1, -2, 3, 4);
        System.out.println(r.toString());
        Rect dst = new Rect();
        r.set(Float.POSITIVE_INFINITY, Float.NEGATIVE_INFINITY, Float.NaN, 0.49999997f);
        r.round(dst); System.out.println(dst.toShortString());
        r.roundOut(dst); System.out.println(dst.toShortString());
        r.set(16777216, 0, 16777220, 5); r.offsetTo(0.5f, -2);
        System.out.println(r.toString());
        RectF disjoint = new RectF(10,10,20,20);
        System.out.println(r.setIntersect(r, disjoint) + "/" + r.toString());
        float[] source = new float[22];
        for (int i = 0; i < source.length; i++) source[i] = (i - 9) * 0.13f;
        ColorMatrix m = new android.graphics.ColorMatrix(source);
        float[] held = m.getArray();
        m.setConcat(m, m);
        System.out.println(held == m.getArray());
        for (int i = 0; i < held.length; i++) System.out.println(Float.floatToIntBits(held[i]));
        m.set(held); m.set(m);
        System.out.println(m.equals(new ColorMatrix(held)) + "/" + m.equals(source));
        held[0] = Float.NaN;
        System.out.println(m.equals(m));
        held[0] = -0.0f; ColorMatrix other = new ColorMatrix(m); held[0] = 0.0f;
        System.out.println(m.equals(other));
        ColorMatrix missingMatrix = null;
        try { new ColorMatrix(missingMatrix); } catch (NullPointerException e) { System.out.println("matrix"); }
        try { new ColorMatrix(new float[0]); }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println("empty"); }
    }
}'''
