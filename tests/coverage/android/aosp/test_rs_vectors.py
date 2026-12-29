from hashlib import sha256
import json
from pathlib import Path
from statistics import median
import subprocess
from tempfile import TemporaryDirectory
import unittest

import rs_vectors as vectors
import summary
import text_utils as zx
import value_classes as values


class AndroidVectors(unittest.TestCase):
    def test_source_and_zx(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, vectors.generate)['probes']
            self.assertEqual([len(p['ids']) for p in probes.values()], [24, 30, 36, 14, 20, 23, 26, 18, 18, 18])
            rows = probes['RenderVectors4']['output'].splitlines()
            self.assertEqual(rows[1::6], ['-128/127/-1/7', '-32768/32767/-129/256',
                             '-2147483648/2147483647/-65537/65536', '-4294967301/4294967303/-123456789/987654321',
                             '-5/10/67108864/-3', '-5/10/67108868/-3'])
            fixtures = [[name, probe['ids'], sha256((root / (name + '.java')).read_bytes()).hexdigest(),
                         probe['output']] for name, probe in probes.items()]
            self.assertEqual(sha256(summary.encode(fixtures)).hexdigest(), summary.SOURCE_FIXTURES['rs_vectors'])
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

    def test_invalid_packing(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            path = root / 'BadPacking.java'
            for expr in ('new FieldPacker()', 'new FieldPacker(new int[2])', 'new FieldPacker(1.5f)',
                         'p.reset(1,2)', 'p.skip(1.0)', 'p.align()', 'p.getData(1)', 'p.subI16(1)',
                         'p.addI8(1)', 'p.addI32(2L)', 'p.addBoolean(0)', 'p.addF32(0.5)', 'p.addU8(255)',
                         'p.addMatrix(new Int4())', 'p.addI32(new Float2())', 'p.addU16(new Short3())',
                         'p.subMatrix5f()', 'p.subDouble1()', 'p.subU8()', 'p.addObj(null)'):
                path.write_text('import android.renderscript.*; public class BadPacking { '
                                'public static void main(String[] args) { FieldPacker p = new FieldPacker(4); '
                                + expr + '; }}')
                with self.subTest(expr=expr), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, path)

    def test_packer_edges(self):
        self.check_edges(vectors.generate, 'PackerEdges', PACKER_EDGES)

    def test_matrix_edges(self):
        self.check_edges(vectors.generate_matrices, 'MatrixEdges', EDGES)

    def check_edges(self, generate, name, source):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            values.build(root, generate)
            path = root / (name + '.java')
            path.write_text(source)
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, path], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, path.stem],
                                               timeout=20)
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, path, profile)), expected)

    def test_matrix_and_packer_measurements(self):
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
        self.assertEqual(set(profile['runs']), {f'RenderMatrix{n}f' for n in (2, 3, 4)} |
                         {'PackScalars', 'Pack2', 'Pack3', 'Pack4'})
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
                    self.assertTrue(all(t > 0 for t in row['samples_ns']))
                    self.assertEqual(median(row['samples_ns']), row['median_ns'])
                if name.startswith('Pack'):
                    for field in ('caller', 'image'):
                        self.assertEqual(len({run[field] for run in runs.values()}), 3)
                    self.assertLess(runs['baseline']['frames'], runs['workload']['frames'])
                    self.assertLess(runs['workload']['frames'], runs['extended']['frames'])
                    continue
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


PACKER_EDGES = '''import android.renderscript.FieldPacker;
import android.renderscript.RSIllegalArgumentException;
import android.renderscript.Int3;
import android.renderscript.Short3;
public class PackerEdges {
    public static void main(String[] args) {
        android.renderscript.FieldPacker p = new android.renderscript.FieldPacker(64);
        byte[] live = p.getData();
        p.addI8((byte)9);
        p.addF64(-0.0);
        p.addI16((short)0x1234);
        p.addI32(new Int3(3,5,7));
        Int3 result = p.subInt3();
        System.out.println(result.x + "/" + result.y + "/" + result.z);
        System.out.println(p.subI16() + "/" + p.subF64() + "/" + p.subI8());
        p.addI8((byte)41); p.align(4); p.reset(1); p.align(4);
        live[3] = -7; System.out.println(p.subI8());
        p.reset(); p.addF32(-0.0f); p.addF32(Float.POSITIVE_INFINITY);
        System.out.println(Float.floatToIntBits(p.subF32()) + "/" + Float.floatToIntBits(p.subF32()));
        p.reset(); p.addI64(9007199254740991L); p.addI64(-9007199254740991L);
        System.out.println(p.subI64() + "/" + p.subI64());
        p.reset(); p.addI8((byte)3); p.addI16((short)300);
        FieldPacker q = new FieldPacker(live); q.reset(4);
        System.out.println(q.subI16() + "/" + q.subI8() + "/" + p.subI16() + "/" + p.subI8());
        p.reset(); p.addI8((byte)2); System.out.println(p.subBoolean());
        p.reset(); p.addI8((byte)94); p.subalign(0); p.addI8((byte)12); System.out.println(live[0]);
        try { p.align(0); } catch (RSIllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { p.subalign(3); } catch (android.renderscript.RSRuntimeException e) { System.out.println(e.getMessage()); }
        try { p.skip(-2); } catch (RSIllegalArgumentException e) { System.out.println(e.getMessage()); }
        try { p.reset(65); } catch (RSIllegalArgumentException e) { System.out.println(e.getMessage()); }
        System.out.println(p.subI8());
        try { p.addU8(new Short3((short)17,(short)256,(short)4)); }
        catch (IllegalArgumentException e) { System.out.println(e.getMessage() + "/" + p.subI8()); }
        try { p.addU16(-1); } catch (IllegalArgumentException e) { System.out.println("u16"); }
        try { p.addU32(4294967296L); } catch (IllegalArgumentException e) { System.out.println("u32"); }
        try { p.addU64(-1L); } catch (IllegalArgumentException e) { System.out.println("u64"); }
        try { new FieldPacker(-1); } catch (NegativeArraySizeException e) { System.out.println("negative"); }
        try { new FieldPacker(null); } catch (NullPointerException e) { System.out.println("null"); }
        FieldPacker small = new FieldPacker(2);
        try { small.addI32(0x12345678); }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println(small.getData()[0] + "/" + small.getData()[1]); }
        small.skip(-1); System.out.println(small.subI16());
        try { small.subI8(); } catch (ArrayIndexOutOfBoundsException e) { System.out.println("empty"); }
    }
}'''
