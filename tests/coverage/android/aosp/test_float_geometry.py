from hashlib import sha256
import json
from pathlib import Path
from statistics import median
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
            self.assertEqual([len(probe['ids']) for probe in probes.values()], [17, 39, 16, 20, 16, 19, 30])
            rows = []
            for name, probe in probes.items():
                path = root / (name + '.java')
                rows.append([name, probe['ids'], sha256(path.read_bytes()).hexdigest(), probe['output']])
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])
            self.assertEqual(sha256(summary.encode(rows)).hexdigest(), summary.SOURCE_FIXTURES['float_geometry'])

            for name, source in [('FloatEdges', EDGES), ('MatrixEdges', MATRIX_EDGES),
                                 ('Matrix44Edges', MATRIX44_EDGES), ('HalfEdges', HALF_EDGES)]:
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

    def test_half_cost(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        report = json.loads((folder / 'android-aosp-float_geometry.json').read_text())
        cost = json.loads((folder / 'android-half-cost.json').read_text())
        script = folder / 'android_half_cost.py'
        self.assertEqual(cost['inputs'][str(script.relative_to(values.ROOT))], sha256(script.read_bytes()).hexdigest())
        self.assertEqual(cost['source'], report['source_sha256'])
        self.assertEqual(cost['sdk'], report['sdk_sha256'])
        self.assertEqual(set(cost['runs']), {'HalfValues', 'HalfBits'})
        for name, runs in cost['runs'].items():
            with self.subTest(name=name):
                self.assertEqual(runs['workload']['caller'], report['artifacts'][name + '.java'])
                expected = report['probes'][name]['output'].encode()
                self.assertEqual(runs['workload']['output'], sha256(expected).hexdigest())
                for field in ('caller', 'image', 'output'):
                    self.assertEqual(len({row[field] for row in runs.values()}), 3)
                frames = []
                for mode, count in [('baseline', 0), ('workload', 256), ('extended', 1024)]:
                    row = runs[mode]
                    self.assertEqual(row['iterations'], count)
                    self.assertEqual(len(row['samples_ns']), 9)
                    self.assertTrue(all(t > 0 for t in row['samples_ns']))
                    self.assertEqual(row['median_ns'], median(row['samples_ns']))
                    frames.append(row['frames'])
                self.assertLess(frames[0], frames[1])
                self.assertLess(frames[1], frames[2])

    def test_product_comparison(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        report = json.loads((folder / 'android-aosp-float_geometry.json').read_text())
        pair = json.loads((folder / 'android-graphics-product.json').read_text())
        before, after = pair['before'], pair['after']
        changed = {key for key, value in before['inputs'].items() if value != after['inputs'][key]}
        self.assertEqual(changed, {'build/ziran-compile', 'src/compiler/frontends/java/android_gl_matrix.h'})
        script = folder / 'android_graphics_product.py'
        self.assertEqual(after['inputs'][str(script.relative_to(values.ROOT))], sha256(script.read_bytes()).hexdigest())
        for name in ('GraphicsMatrix', 'GraphicsMatrix44'):
            with self.subTest(name=name):
                self.assertNotEqual(before['images'][name]['image'], after['images'][name]['image'])
                for batch in (before, after):
                    self.assertEqual(batch['source'], report['source_sha256'])
                    self.assertEqual(batch['sdk'], report['sdk_sha256'])
                    row = batch['images'][name]
                    self.assertEqual(row['caller'], report['artifacts'][name + '.java'])
                    expected = report['probes'][name]['output'].encode()
                    self.assertEqual(row['output'], sha256(expected).hexdigest())
                    for target in ('zx', 'portable'):
                        samples = row[target]['samples_ns']
                        self.assertEqual(len(samples), 9)
                        self.assertTrue(all(sample > 0 for sample in samples))
                        self.assertEqual(median(samples), row[target]['median_ns'])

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
                         'Matrix.translateM(a,0,1,2,3,4,5)', 'Matrix.rotateM(a,0,1,2,3,4.0)',
                         'new Matrix44(1)', 't.setValues(new int[16])', 't.getValues(new double[16])',
                         't.set(0,0,0.5)', 't.get(0.5f,1)', 't.scale(1,2)', 't.rotate(1)', 't.concat(m)',
                         't.map(1,2,3)', 't.map(1,2,3,4,new int[4])', 't.map4(1,2,3,4)', 't.invert(a)',
                         'new Half()', 'new Half(false)', 'Half.valueOf(1.0)', 'Half.toHalf(1.0)',
                         'Half.min(1,2)', 'Half.parseHalf(1)', 'Half.round()', 'Half.toFloat((short)1,2)',
                         'new Half(1).compareTo(r)', 'new Half(1).halfValue(2)']:
                caller.write_text('import android.graphics.*; import android.opengl.Matrix; import android.util.Half; public class BadGeometry { '
                                  'public static void main(String[] args) { RectF r = new RectF(); '
                                  'PointF p = new PointF(); ColorMatrix m = new ColorMatrix(); '
                                  'Matrix44 t = new Matrix44(); float[] a = new float[16]; ' + stmt + '; }}')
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


MATRIX44_EDGES = '''import android.graphics.Matrix44;
public class Matrix44Edges {
    static void dump(Matrix44 m) {
        float[] a = new float[16];
        m.getValues(a);
        for (int i = 0; i < 16; i++) System.out.println(Float.floatToIntBits(a[i]));
    }
    public static void main(String[] args) {
        Matrix44 a = new android.graphics.Matrix44();
        Matrix44 b = new Matrix44();
        a.set(3, 0, -0.0f);
        System.out.println(a.isIdentity() + "/" + a.equals(b) + "/" + a.hashCode());
        a.set(3, 0, Float.NaN);
        b.set(3, 0, Float.NaN);
        System.out.println(a.equals(b) + "/" + a.isIdentity());
        a.set(0, 0, Float.POSITIVE_INFINITY);
        a.set(0, 1, Float.POSITIVE_INFINITY);
        System.out.println(a.hashCode());
        a.reset();
        a.translate(2, 3, -5).scale(1, 1, 0);
        System.out.println(a.invert());
        dump(a);
        a.reset();
        a.scale(1, -1, 0.00000005f);
        System.out.println(a.invert());
        dump(a);
        a.reset();
        a.rotate(25, 1, 2, -3);
        dump(a);
        float[] data = new float[16];
        for (int j = 0; j < 12; j++) {
            for (int i = 0; i < 16; i++) data[i] = ((i * i + j + 1) % (13 + j) - 4) * 0.073f;
            a.setValues(data);
            a.concat(a);
            dump(a);
            System.out.println(a.invert());
            dump(a);
        }
        float[] p = a.map(1, 2, 3, 4);
        float[] q = a.map(1, 2, 3, 4);
        p[0] = -99;
        System.out.println((p == q) + "/" + Float.floatToIntBits(q[0]));
        try { a.get(0,4); } catch (IllegalArgumentException e) { System.out.println("column"); }
        try { a.set(1,-1,3); } catch (IllegalArgumentException e) { System.out.println("negative"); }
        try { a.set(4,0,1); } catch (IllegalArgumentException e) { System.out.println("row"); }
        try { a.getValues(new float[17]); } catch (IllegalArgumentException e) { System.out.println("long"); }
        try { a.setValues(new float[15]); } catch (IllegalArgumentException e) { System.out.println("short"); }
        try { a.map(0,0,0,1,new float[5]); } catch (IllegalArgumentException e) { System.out.println("dest"); }
        try { a.map(0,0,0,1,null); } catch (NullPointerException e) { System.out.println("map"); }
        try { a.setValues(null); } catch (NullPointerException e) { System.out.println("input"); }
        try { a.concat(null); } catch (NullPointerException e) { System.out.println("other"); }
        dump(a);
    }
}'''


HALF_EDGES = '''import android.util.*;
import static android.util.Half.toFloat;
public class HalfEdges {
    public static void main(String[] args) {
        int bits = 0, order = 0, integral = 0, floating = 0;
        for (int i = 0; i < 65536; i++) {
            short h = (short)i;
            short k = (short)(i * 197 + 31);
            bits = 31 * bits + Half.halfToIntBits(h) + Half.copySign(h,k) + Half.getExponent(h);
            order = 31 * order + Half.compare(h,k) + Half.min(h,k) - Half.max(h,k);
            integral = 31 * integral + Half.ceil(h) + 3 * Half.floor(h) + 5 * Half.round(h) + 7 * Half.trunc(h);
            floating = 31 * floating + Float.floatToIntBits(toFloat(h));
            if (!Half.isNaN(h) && Half.toHalf(toFloat(h)) != h) System.out.println(i);
        }
        System.out.println(bits + "/" + order + "/" + integral + "/" + floating);
        Half a = new android.util.Half((short)0xbc00);
        Object b = a;
        System.out.println((b instanceof Half) + "/" + a.equals(b) + "/" + a.equals("-1.0"));
        System.out.println(Half.toHexString(Half.MIN_NORMAL) + "/" + Half.toHexString((short)0x3c10));
        System.out.println(Half.toHexString(Half.NaN) + "/" + Half.toHexString(Half.NEGATIVE_INFINITY));
        System.out.println(Half.parseHalf("-2.75f") + "/" + Half.valueOf("NaN").isNaN());
        System.out.println(Half.parseHalf("  -0x1.8p+2F ") + "/" + Half.parseHalf("0x.8P-23"));
        String[] invalid = {"bad", "0x10", "0b10", "1e", "", "0x1p-", "Infinityf", "--2"};
        for (String t : invalid) {
            try { Half.parseHalf(t); } catch (NumberFormatException e) { System.out.println(t); }
        }
        try { new Half((String)null); } catch (NullPointerException e) { System.out.println("null"); }
        try { a.compareTo(null); } catch (NullPointerException e) { System.out.println("compare"); }
    }
}'''
