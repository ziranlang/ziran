"""Verify the reference class loader never measures host XML implementations."""

import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from urllib.parse import unquote, urlparse

import constants
import run


class LoaderTest(unittest.TestCase):
    def test_java_enum_requires_exact_module_bytes(self):
        pin = run.load_pin()
        jar = run.resolve_jar(pin)
        run.verify(jar, pin)
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            modules = root / 'modules'
            owner = 'java/time/Month'
            constants.write_modules(jar, [dict(member='values', id=owner + '#values()[L' + owner + ';')], modules)
            source = root / 'EnumProbe.java'
            source.write_text('public class EnumProbe { public static void main(String[] args) { '
                              'System.out.println(java.time.Month.values().length); } }')
            loader = Path(__file__).with_name('SdkProbeLoader.java')
            subprocess.run(['javac', '--release', '21', '-d', root, loader, source], check=True)
            args = ['-cp', root, 'SdkProbeLoader', jar, root, 'EnumProbe', owner]
            rejected = subprocess.run(['java', *args], capture_output=True, text=True)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn('Unpatched SDK enum', rejected.stderr)
            patch = modules / 'regular' / 'java.base'
            cmd = ['java', '--patch-module', f'java.base={patch}', *args]
            self.assertEqual(subprocess.check_output(cmd), b'12\n')
            # Change source-file metadata without invalidating JVM bytecode.
            target = patch / (owner + '.class')
            original = target.read_bytes()
            self.assertIn(b'Month.java', original)
            target.write_bytes(original.replace(b'Month.java', b'Other.java'))
            wrong = subprocess.run(cmd, capture_output=True, text=True)
            self.assertNotEqual(wrong.returncode, 0)
            self.assertIn('Wrong SDK enum', wrong.stderr)

    def test_shared_enum_uses_selected_sdk(self):
        pin = run.load_pin()
        jar = run.resolve_jar(pin)
        run.verify(jar, pin)
        build = Path(__file__).resolve().parents[3] / 'build'
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            source = root / 'Shared.java'
            source.write_text("""public class Shared {
    public static void main(String[] args) {
        System.out.println(javax.net.ssl.SSLEngineResult.HandshakeStatus.values().length);
        System.out.println(javax.net.ssl.SSLEngineResult.Status.OK.ordinal());
        System.out.println(javax.net.ssl.SSLEngineResult.HandshakeStatus.FINISHED.ordinal());
    }
}
""")
            loader = Path(__file__).with_name('SdkProbeLoader.java')
            subprocess.run(['javac', '--release', '21', '-d', root, loader, source], check=True)
            java = ['java', '-cp', root]
            jdk = subprocess.check_output([*java, 'Shared'])
            android = subprocess.check_output([*java, 'SdkProbeLoader', jar, root, 'Shared'])
            self.assertNotEqual(jdk, android)
            image = root / 'shared.zx'
            compile_cmd = [build / 'ziran-compile', 'source', source, '-o', image]
            env = os.environ.copy()
            env.pop('ZIRAN_JAVA_ENUM_SDK', None)
            for sdk, reference in [(None, jdk), ('jdk-21', jdk), ('android-37.0', android)]:
                with self.subTest(sdk=sdk):
                    if sdk:
                        env['ZIRAN_JAVA_ENUM_SDK'] = sdk
                    subprocess.run(compile_cmd, env=env, check=True)
                    self.assertEqual(subprocess.check_output([build / 'ziran-run', image]), reference)
            env['ZIRAN_JAVA_ENUM_SDK'] = 'unknown'
            rejected = subprocess.run(compile_cmd, env=env, capture_output=True, text=True)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn('ZIRAN_JAVA_ENUM_SDK', rejected.stderr)

    def test_protected_fields_require_the_declaring_package(self):
        pin = run.load_pin()
        jar = run.resolve_jar(pin)
        run.verify(jar, pin)
        build = Path(__file__).resolve().parents[3] / 'build'
        with tempfile.TemporaryDirectory() as scratch:
            root = Path(scratch)
            source = root / 'Read.java'
            image = root / 'read.zx'
            name = 'android.icu.util.Calendar.ONE_HOUR'
            for imported, expression in [('', name), (f'import static {name};', 'ONE_HOUR'),
                                         ('import static android.icu.util.Calendar.*;', 'ONE_HOUR')]:
                body = (imported + ' public class Read { public static void main(String[] args) { '
                        f'System.out.println({expression});' + ' } }')
                javac = ['javac', '-cp', jar, '-d', root, source]
                compile_cmd = [build / 'ziran-compile', 'source', source, '-o', image]
                with self.subTest(expression=expression, imported=imported):
                    source.write_text('package android.icu.util; ' + body)
                    subprocess.run(javac, check=True)
                    expected = subprocess.check_output(['java', '-cp', root, 'android.icu.util.Read'])
                    self.assertEqual(expected, b'3600000\n')
                    subprocess.run(compile_cmd, check=True)
                    self.assertEqual(subprocess.check_output([build / 'ziran-run', image]), expected)
                    source.write_text('package android.icu.util.other; ' + body)
                    for command in (javac, compile_cmd):
                        result = subprocess.run(command, capture_output=True, text=True)
                        self.assertNotEqual(result.returncode, 0, command)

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
