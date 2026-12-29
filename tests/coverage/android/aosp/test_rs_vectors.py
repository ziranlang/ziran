from pathlib import Path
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
            self.assertEqual([len(p['ids']) for p in probes.values()], [24, 30, 36])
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
