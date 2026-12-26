"""Verify the reference class loader never measures host XML implementations."""

from pathlib import Path
import subprocess
import tempfile
import unittest
from urllib.parse import unquote, urlparse

import run


class LoaderTest(unittest.TestCase):
    def test_protected_class_is_not_a_public_source_type(self):
        pin = run.load_pin()
        jar = run.resolve_jar(pin)
        run.verify(jar, pin)
        compiler = Path(__file__).resolve().parents[3] / 'build/ziran-compile'
        name = 'android.content.AsyncQueryHandler.WorkerArgs'
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            source = root / 'Denied.java'
            for prefix, target in [('', name), (f'import {name};', 'WorkerArgs')]:
                source.write_text(prefix + ' public class Denied { public static void main(String[] args) { '
                                  f'System.out.println({target}.class.getName());' + ' } }')
                for command, expected in [(['javac', '-cp', jar, source], 'protected access'),
                                          ([compiler, 'source', source, '-o', root / 'denied.zx'],
                                           'unsupported import' if prefix else 'unknown binding android')]:
                    with self.subTest(target=target, compiler=command[0]):
                        result = subprocess.run(command, capture_output=True, text=True)
                        self.assertNotEqual(result.returncode, 0)
                        self.assertIn(expected, result.stderr)

    def test_sdk_origin_and_missing_jar(self):
        pin = run.load_pin()
        jar = run.resolve_jar(pin)
        run.verify(jar, pin)
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            probe = root / 'ProbeOrigin.java'
            probe.write_text('''public class ProbeOrigin {
    public static void main(String[] args) throws Exception {
        Class<?>[] types = {javax.xml.parsers.DocumentBuilder.class, org.w3c.dom.Document.class,
                           org.xml.sax.Attributes.class, javax.microedition.khronos.egl.EGL.class,
                           android.Manifest.permission.class,
                           ProbeOrigin.class.getClassLoader().loadClass("android.widget.Filter$FilterResults")};
        for (Class<?> t : types) {
            if (t.getClassLoader() != ProbeOrigin.class.getClassLoader()
                || t.getClassLoader().loadClass(t.getName()) != t) throw new AssertionError();
            System.out.println(t.getProtectionDomain().getCodeSource().getLocation().toURI());
        }
    }
}
''')
            loader = Path(__file__).with_name('SdkProbeLoader.java')
            subprocess.run(['javac', '--release', '21', '-d', root, loader], check=True)
            subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath',
                            jar, '-d', root, probe], check=True)
            cmd = ['java', '-cp', root, 'SdkProbeLoader']
            output = subprocess.check_output([*cmd, jar, root, 'ProbeOrigin'], text=True)
            self.assertEqual([Path(unquote(urlparse(url).path)) for url in output.splitlines()], [jar] * 6)
            missing = subprocess.run([*cmd, root / 'absent.jar', root, 'ProbeOrigin'],
                                     capture_output=True, text=True)
            self.assertNotEqual(missing.returncode, 0)
            self.assertIn('javax/xml/parsers/DocumentBuilder', missing.stderr)


if __name__ == '__main__':
    unittest.main()
