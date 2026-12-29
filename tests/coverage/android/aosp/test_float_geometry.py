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
            self.assertEqual([len(probe['ids']) for probe in probes.values()], [17, 39, 16, 20])
            rows = []
            for name, probe in probes.items():
                path = root / (name + '.java')
                rows.append([name, probe['ids'], sha256(path.read_bytes()).hexdigest(), probe['output']])
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])
            self.assertEqual(sha256(summary.encode(rows)).hexdigest(), summary.SOURCE_FIXTURES['float_geometry'])

            for name, source in [('FloatEdges', EDGES), ('MatrixEdges', MATRIX_EDGES)]:
                self.check_edges(root, name, source)

    def check_edges(self, root, name, source):
        caller = root / (name + '.java')
        caller.write_text(source)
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
                         'm.getArray(0)', 'm.setSaturation()', 'm.postConcat(r)', 'm.setYUV2RGB(1)',
                         'new Matrix(1)', 'Matrix.length(1,2)', 'Matrix.length(1,2,3.0)',
                         'Matrix.setIdentityM(new double[16],0)', 'Matrix.setIdentityM(a,1.2f)',
                         'Matrix.multiplyMM(a,0,a,1,a)', 'Matrix.multiplyMV(a,0,1,2,3,4)',
                         'Matrix.scaleM(a,0,a,0,1)', 'Matrix.rotateM(a,1,a,1,1,1)',
                         'Matrix.translateM(a,0,1,2,3,4,5)', 'Matrix.rotateM(a,0,1,2,3,4.0)']:
                caller.write_text('import android.graphics.*; import android.opengl.Matrix; public class BadGeometry { '
                                  'public static void main(String[] args) { RectF r = new RectF(); '
                                  'PointF p = new PointF(); ColorMatrix m = new ColorMatrix(); float[] a = new float[16]; ' + stmt + '; }}')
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


MATRIX_EDGES = '''import android.opengl.*;
import static android.opengl.Matrix.setIdentityM;
public class MatrixEdges {
    static void dump(float[] a) {
        for (int i = 0; i < a.length; i++) System.out.println(Float.floatToIntBits(a[i]));
    }
    public static void main(String[] args) {
        float[] a = new float[24];
        float[] b = new float[16];
        setIdentityM(a, 1);
        android.opengl.Matrix.scaleM(a, 1, 1, 2, 0);
        System.out.println(Matrix.invertM(a, 3, a, 1));
        dump(a);
        setIdentityM(a, 1);
        Matrix.scaleM(a, 1, 1, 2, 0.000000001f);
        System.out.println(Matrix.invertM(a, 3, a, 1));
        dump(a);
        for (int j = 1; j <= 12; j++) {
            for (int i = 0; i < a.length; i++) a[i] = ((j + 17 * i * i) % (31 + j) - 11) * 0.073f;
            System.out.println(Matrix.invertM(b, 0, a, 4));
            dump(b);
            Matrix.multiplyMM(a, 1, a, 0, a, 5);
            Matrix.multiplyMV(a, 4, a, 1, a, 2);
            dump(a);
        }
        Matrix.transposeM(a, 1, a, 1);
        Matrix.scaleM(a, 4, a, 1, 2, -3, -0.0f);
        Matrix.translateM(a, 2, a, 4, 0.4f, 7, 0.33f);
        dump(a);
        Matrix.setLookAtM(b, 0, 1, 2, 3, 1, 2, 3, 0, 1, 0);
        dump(b);
        Matrix.setRotateM(b, 0, 55, 0, 0, 0);
        dump(b);
        for (int i = 0; i < 16; i++) { a[i] = -0.0f; b[i] = 1; }
        Matrix.multiplyMM(b, 0, a, 0, b, 0);
        dump(b);
        try { Matrix.multiplyMM(null, 0, a, 0, b, 0); } catch (IllegalArgumentException e) { System.out.println("null"); }
        try { Matrix.multiplyMV(a, 0, b, 1, a, 1); } catch (IllegalArgumentException e) { System.out.println("short"); }
        try { Matrix.setRotateEulerM2(b, -1, 1, 2, 3); } catch (IllegalArgumentException e) { System.out.println("offset"); }
        try { Matrix.frustumM(b, 0, -1, 2, 0, 1, 0, 10); } catch (IllegalArgumentException e) { System.out.println("near"); }
        try { Matrix.orthoM(b, 0, -1, 2, 1, 1, 0, 10); } catch (IllegalArgumentException e) { System.out.println("height"); }
        try { Matrix.setIdentityM(null, 0); } catch (NullPointerException e) { System.out.println("identity"); }
        try { Matrix.setIdentityM(b, 1); } catch (ArrayIndexOutOfBoundsException e) { System.out.println("bounds"); }
    }
}'''
