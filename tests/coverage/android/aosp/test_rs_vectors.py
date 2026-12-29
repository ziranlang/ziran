from hashlib import sha256
import json
from pathlib import Path
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import unittest

import rs_vectors as vectors
import text_utils as zx
import value_classes as values


class AndroidVectors(unittest.TestCase):
    def test_source_and_zx(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, vectors.generate)['probes']
            self.assertEqual([len(p['ids']) for p in probes.values()], [24, 30, 36, 14, 20, 23])
            rows = probes['RenderVectors4']['output'].splitlines()
            self.assertEqual(rows[1::6], ['-128/127/-1/7', '-32768/32767/-129/256',
                             '-2147483648/2147483647/-65537/65536', '-4294967301/4294967303/-123456789/987654321',
                             '-5/10/67108864/-3', '-5/10/67108868/-3'])
            for name, probe in probes.items():
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, root / (name + '.java'), profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])

    def test_qualified_and_wildcard(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            path = root / 'VectorNames.java'
            path.write_text('''import android.renderscript.*;
public class VectorNames { public static void main(String[] args) {
    android.renderscript.Int2 a = new android.renderscript.Int2(1, 2);
    Float2 b = new Float2(4.5f, 5.5f);
    System.out.println(a.x + a.y + (int)b.x);
}}''')
            self.assertEqual(zx.run_image(zx.compile_image(root, path)), b'7\n')

    def test_invalid_arity_and_component(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            path = root / 'BadVector.java'
            for expr in ('new Int2(1)', 'new Int2(1, 2, 3)', 'new Int2().z'):
                path.write_text('import android.renderscript.Int2; public class BadVector { '
                                'public static void main(String[] args) { System.out.println(' + expr + '); }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, path)

    def test_invalid_matrices(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            path = root / 'BadMatrix.java'
            for expr in ('new Matrix2f(new int[4])', 'new Matrix4f(1, 2)', 'a.get(0.5f, 1)', 'a.set(1, 1, 1.5)',
                         'a.loadTranslate(2, 3)', 'a.inverse()', 'b.loadRotate(0, 1)', 'b.loadScale(2)',
                         'b.multiply(a)', 'c.load(b)', 'c.rotate(90)', 'c.loadMultiply(c, a)',
                         'c.loadOrthoWindow(2.5f, 3)', 'c.loadPerspective(1, 2, 3)', 'c.transpose(1)',
                         'c.invert(true)', 'a.loadRotatePlane(45)'):
                path.write_text('import android.renderscript.*; public class BadMatrix { '
                                'public static void main(String[] args) { Matrix2f a = new Matrix2f(); '
                                'Matrix3f b = new Matrix3f(); Matrix4f c = new Matrix4f(); ' + expr + '; }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, path)

    def test_matrix_edges(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            values.build(root, vectors.generate_matrices)
            path = root / 'MatrixEdges.java'
            path.write_text(EDGES)
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, path], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, path.stem],
                                               timeout=20)
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, path, profile)), expected)

    def test_matrix_measurements(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        receipt = folder / 'android-aosp-rs_vectors.json'
        report = json.loads(receipt.read_text())
        profile = json.loads((folder / 'android-matrix-cost.json').read_text())
        for path in (receipt, folder / 'android_matrix_cost.py', Path(vectors.__file__)):
            key = str(path.relative_to(values.ROOT))
            self.assertEqual(profile['inputs'][key], sha256(path.read_bytes()).hexdigest())
        artifacts = report['artifacts']
        self.assertEqual(profile['worker'], artifacts['worker'])
        self.assertEqual(profile['inputs']['build/ziran-compile'], artifacts['compiler'])
        self.assertEqual(profile['source'], report['source_sha256'])
        self.assertEqual(profile['sdk'], report['sdk_sha256'])
        self.assertEqual(set(profile['runs']), {f'RenderMatrix{n}f' for n in (2, 3, 4)})
        for name, runs in profile['runs'].items():
            with self.subTest(name=name):
                self.assertEqual(runs['workload']['caller'], artifacts[name + '.java'])
                output = report['probes'][name]['output'].encode()
                self.assertEqual(runs['workload']['output'], sha256(output).hexdigest())
                self.assertEqual(len({run['output'] for run in runs.values()}), 3)
                for mode, count in [('baseline', 0), ('workload', 64), ('extended', 256)]:
                    row = runs[mode]
                    self.assertEqual(row['iterations'], count)
                    self.assertEqual(len(row['samples_ns']), 9)
                    self.assertEqual(median(row['samples_ns']), row['median_ns'])
                baseline, normal, extended = (runs[mode]['calls']['java_f32']
                                              for mode in ('baseline', 'workload', 'extended'))
                self.assertGreater(normal, baseline)
                self.assertEqual(extended - baseline, 4 * (normal - baseline))

    def test_matrix_rounding_comparison(self):
        folder = values.ROOT / 'tests/benchmarks/coverage'
        report = json.loads((folder / 'android-aosp-rs_vectors.json').read_text())
        pair = json.loads((folder / 'android-matrix-rounding.json').read_text())
        self.assertEqual((pair['source'], pair['sdk']), (report['source_sha256'], report['sdk_sha256']))
        before, after = pair['before'], pair['after']
        changed = {key for key, value in before['inputs'].items() if value != after['inputs'][key]}
        self.assertEqual(changed, {'build/ziran-compile', 'src/compiler/frontends/java/rs_matrices.h'})
        script = folder / 'android_matrix_rounding.py'
        self.assertEqual(after['inputs'][str(script.relative_to(values.ROOT))], sha256(script.read_bytes()).hexdigest())
        for name in ('RenderMatrix2f', 'RenderMatrix3f', 'RenderMatrix4f'):
            with self.subTest(name=name):
                old, new = before['images'][name], after['images'][name]
                self.assertNotEqual(old['image'], new['image'])
                self.assertLess(new['java_f32'], old['java_f32'])
                expected = report['probes'][name]['output'].encode()
                for row in (old, new):
                    self.assertEqual(row['caller'], report['artifacts'][name + '.java'])
                    self.assertEqual(row['output'], sha256(expected).hexdigest())
                    self.assertEqual(len(row['samples_ns']), 9)
                    self.assertEqual(median(row['samples_ns']), row['median_ns'])


EDGES = '''import android.renderscript.Matrix2f;
import android.renderscript.Matrix3f;
import android.renderscript.Matrix4f;
public class MatrixEdges {
    static void show(float[] a) {
        for (int i = 0; i < a.length; i++) System.out.println(Float.floatToIntBits(a[i]));
    }
    public static void main(String[] args) {
        android.renderscript.Matrix2f a = new android.renderscript.Matrix2f();
        float[] held = a.getArray();
        a.set(0, 2, -7);
        a.set(1, -1, 2);
        System.out.println(a.get(1, 0) + "/" + a.get(0, 1));
        a.loadMultiply(a, a);
        show(held);
        a.multiply(a);
        System.out.println(held == a.getArray());
        show(held);
        try { new Matrix2f(null); } catch (NullPointerException e) { System.out.println("null"); }
        try { new Matrix3f(new float[8]); } catch (ArrayIndexOutOfBoundsException e) { System.out.println("short"); }
        try { a.get(-1,1); } catch (ArrayIndexOutOfBoundsException e) { System.out.println("low"); }
        try { a.set(1,2,0); } catch (ArrayIndexOutOfBoundsException e) { System.out.println("high"); }
        try { a.load(null); } catch (NullPointerException e) { System.out.println("load"); }
        try { a.multiply(null); } catch (NullPointerException e) { System.out.println("multiply"); }
        Matrix3f b = new Matrix3f();
        b.loadRotate(27, 0, 0, 0);
        show(b.getArray());
        b.loadRotate(-85.25f, 0.37f, 0.23f, -1.2f);
        b.loadMultiply(new Matrix3f(b.getArray()), b);
        show(b.getArray());
        Matrix4f c = new Matrix4f();
        float[] live = c.getArray();
        c.loadScale(1, 1, 0);
        System.out.println(c.inverse());
        show(live);
        c.loadScale(1, 1, 0.00000099f);
        System.out.println(c.inverseTranspose());
        show(live);
        c.loadScale(1, 1, 0.00000101f);
        System.out.println(c.inverse());
        show(live);
        c.loadProjectionNormalized(240, 321);
        show(live);
        c.loadOrtho(1,1,0,0,1,1);
        show(live);
        c.loadPerspective(60, 1.33f, 0.07f, 531);
        c.translate(7, -2, 0.1f);
        c.rotate(57, 0.2f, 0.3f, 0.4f);
        System.out.println(c.inverseTranspose());
        show(live);
        System.out.println(live == c.getArray());
    }
}'''
