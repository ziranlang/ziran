import os
from pathlib import Path
import subprocess
import tempfile
import unittest

import java_types as types


class JavaTypesTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def compile_probe(self, owners=None, *, isolated=False):
        jar, rows = types.prepare(self.root, owners, isolated=isolated)
        source = self.root / 'JavaTypes.java'
        source.write_text(types.source(rows))
        subprocess.run(['javac', '-d', self.root, types.HERE / 'JavaTypeLoader.java'], check=True)
        subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none',
                        '-bootclasspath', jar, '-d', self.root, source], check=True)
        return rows, types.reference(self.root, jar, rows)

    def test_origin(self):
        owner = 'java/sql/Date'
        _, cmd = self.compile_probe([owner])
        self.assert_rejected(['java', *cmd[3:]], 'Unpatched SDK type')
        target = self.root / 'modules/java.sql/java/sql/Date.class'
        data = target.read_bytes()
        self.assertIn(b'Stub!', data)
        target.write_bytes(data.replace(b'Stub!', b'Other'))
        self.assert_rejected(cmd, 'Wrong SDK type')

    def test_isolated_types(self):
        rows, cmd = self.compile_probe(isolated=True)
        self.assertEqual(len(rows), 23)
        self.assertIn('java/lang/Iterable', {row['id'] for row in rows})
        self.assertTrue(all(types.module_for(row['id']) is None for row in rows))
        expected = ''.join(f'{i}:true\n' for i in range(len(rows)))
        result = subprocess.run(cmd, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout[:500] + result.stderr[-1000:])
        self.assertEqual(result.stdout, expected)
        self.assert_rejected([*cmd[:2], *cmd[4:]], 'Unpatched SDK type')
        target = self.root / 'isolated-modules/java.base/java/util/zip/ZipFile.class'
        data = target.read_bytes()
        self.assertIn(b'Stub!', data)
        target.write_bytes(data.replace(b'Stub!', b'Other'))
        self.assert_rejected(cmd, 'Wrong SDK type')

    def test_time_unit_reference(self):
        # TimeUnit is used by the regular archive loader. Its SDK definition
        # has a different declaration order from the host JDK.
        owner = 'java/util/concurrent/TimeUnit'
        jar, rows = types.prepare(self.root, [owner], isolated=True)
        source = types.HERE / 'TimeUnitProbe.java'
        subprocess.run(['javac', '--release', '21', '-d', self.root,
                        types.HERE / 'JavaTypeLoader.java'], check=True)
        subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none',
                        '-bootclasspath', jar, '-d', self.root, source], check=True)
        cmd = types.reference(self.root, jar, rows, 'TimeUnitProbe')
        expected = ''.join(f'{i}:true\n' for i in range(9))
        self.assertEqual(subprocess.check_output(cmd, text=True), expected)
        host = subprocess.check_output(['java', '-cp', self.root, 'TimeUnitProbe'], text=True)
        self.assertNotEqual(host, expected)
        self.check_profiles(source, host.encode(), expected.encode())

    def assert_rejected(self, command, error):
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(error, result.stderr)
        self.assertEqual(result.stdout, '')

    def test_enum_modifiers_follow_profile(self):
        source = self.root / 'EnumFlags.java'
        source.write_text('public class EnumFlags { public static void main(String[] args) { '
                          'System.out.println(java.awt.font.NumericShaper.Range.class.getModifiers()); } }')
        subprocess.run(['javac', '-d', self.root, source], check=True)
        jdk = subprocess.check_output(['java', '-cp', self.root, 'EnumFlags'])
        self.assertEqual(jdk, b'16393\n')
        self.check_profiles(source, jdk, b'16409\n')

    def check_profiles(self, source, jdk, android):
        repo = types.HERE.parents[3]
        image = self.root / 'profile.zx'
        for sdk, expected in [(None, jdk), ('jdk-21', jdk), ('android-37.0', android)]:
            with self.subTest(sdk=sdk):
                env = os.environ.copy()
                env.pop('ZIRAN_JAVA_ENUM_SDK', None)
                if sdk:
                    env['ZIRAN_JAVA_ENUM_SDK'] = sdk
                subprocess.run([repo / 'build/ziran-compile', 'source', source, '-o', image],
                               cwd=repo, check=True, env=env)
                self.assertEqual(subprocess.check_output([repo / 'build/ziran-run', image]), expected)

    def test_behavior(self):
        rows, cmd = self.compile_probe()
        expected = ''.join(f'{i}:true\n' for i in range(len(rows)))
        result = subprocess.run(cmd, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout[:500] + result.stderr[:500])
        self.assertEqual(result.stdout, expected)
        repo = types.HERE.parents[3]
        image = self.root / 'main.zx'
        subprocess.run([repo / 'build/ziran-compile', 'source', self.root / 'JavaTypes.java',
                        '-o', image], cwd=repo, check=True,
                       env=dict(os.environ, ZIRAN_JAVA_ENUM_SDK='android-37.0'))
        output = subprocess.check_output([repo / 'build/ziran-run', image], cwd=repo, text=True)
        lines = output.splitlines()
        self.assertEqual(len(rows), 1061)
        self.assertIn('java/security/AllPermission', {row['id'] for row in rows})
        self.assertEqual({r['id'] for r in rows if r.get('binary_only')}, {
            'java/security/cert/CertPath$CertPathRep', 'java/security/cert/Certificate$CertificateRep'})
        self.assertEqual(len({r['id'] for r in rows}), len(rows))
        self.assertEqual(len(lines), len(rows))
        self.assertEqual(output, expected)
