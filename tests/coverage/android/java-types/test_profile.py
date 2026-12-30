"""Regression cases for platform-controlled class lookup and module selection."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from bootstrap import patchable
import sdk_profile


class PlatformProfileTest(unittest.TestCase):
    def test_generated_tables(self):
        sdk_profile.generate()

    def test_patch_excludes_runtime_dependencies(self):
        for owner in ('java/lang/Object', 'java/io/FileInputStream',
                      'java/util/zip/ZipFile', 'java/lang/ref/Reference',
                      'java/lang/invoke/VarHandle$AccessMode', 'java/util/concurrent/TimeUnit'):
            self.assertFalse(patchable(owner), owner)
        for owner in ('java/io/Console', 'java/util/stream/Gatherer$Integrator',
                      'java/lang/LinkageError', 'java/util/stream/Collector$Characteristics',
                      'java/net/URLConnection', 'java/util/jar/JarFile', 'java/lang/Thread$State',
                      'java/lang/ref/Cleaner$Cleanable', 'java/io/Serializable', 'java/util/Map$Entry',
                      'java/util/concurrent/Executors', 'java/security/acl/Acl'):
            self.assertTrue(patchable(owner), owner)

    def test_class_modifiers_follow_the_platform(self):
        root = sdk_profile.ROOT
        with tempfile.TemporaryDirectory() as scratch:
            src = Path(scratch) / 'Modifiers.java'
            image = src.with_suffix('.zx')
            src.write_text('''public class Modifiers {
    public static void main(String[] args) {
        System.out.println(java.io.Console.class.getModifiers());
        System.out.println(java.io.ObjectStreamClass.class.getModifiers());
        System.out.println(java.util.concurrent.Executors.class.getModifiers());
    }
}
''')
            subprocess.run(['javac', src], check=True)
            jdk = subprocess.check_output(['java', '-cp', scratch, 'Modifiers'])
            self.assertEqual(jdk, b'1\n17\n1\n')
            for platform, expected in [(None, jdk), ('jdk-21', jdk),
                                       ('android-37.0', b'17\n1\n17\n')]:
                with self.subTest(platform=platform):
                    env = os.environ.copy()
                    env.pop('ZIRAN_JAVA_ENUM_SDK', None)
                    if platform:
                        env['ZIRAN_JAVA_ENUM_SDK'] = platform
                    subprocess.run(['build/ziran-compile', 'source', src, '-o', image],
                                   cwd=root, env=env, check=True)
                    result = subprocess.check_output(['build/ziran-run', image], cwd=root)
                    self.assertEqual(result, expected)

    def test_android_literals_without_constructors(self):
        # The class predicates still need their Android helpers even when
        # there is no constructor or static call to select the implementation.
        with tempfile.TemporaryDirectory() as scratch:
            src = Path(scratch) / 'Literals.java'
            image = src.with_suffix('.zx')
            src.write_text('''import android.graphics.PointF;
public class Literals {
    public static void main(String[] args) {
        System.out.println(PointF.class.getName());
        System.out.println(android.opengl.Matrix.class.getName());
        System.out.println(android.health.connect.datatypes.SleepSessionRecord.Stage.class.getName());
        System.out.println(android.util.SparseIntArray.class.isInstance(null));
    }
}
''')
            env = dict(os.environ, ZIRAN_JAVA_ENUM_SDK='android-37.0')
            subprocess.run(['build/ziran-compile', 'source', src, '-o', image],
                           cwd=sdk_profile.ROOT, env=env, check=True)
            result = subprocess.check_output(['build/ziran-run', image], cwd=sdk_profile.ROOT)
            self.assertEqual(result, b'android.graphics.PointF\nandroid.opengl.Matrix\n'
                             b'android.health.connect.datatypes.SleepSessionRecord$Stage\nfalse\n')
