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

    def compile_probe(self, owners=None):
        jar, rows = types.prepare(self.root, owners)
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

    def assert_rejected(self, command, error):
        result = subprocess.run(command, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(error, result.stderr)
        self.assertEqual(result.stdout, '')

    def test_behavior(self):
        rows, cmd = self.compile_probe()
        expected = ''.join(f'{i}:true\n' for i in range(len(rows)))
        result = subprocess.run(cmd, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout[:500] + result.stderr[:500])
        self.assertEqual(result.stdout, expected)
        repo = types.HERE.parents[3]
        image = self.root / 'main.zx'
        subprocess.run([repo / 'build/ziran-compile', 'source', self.root / 'JavaTypes.java',
                        '-o', image], cwd=repo, check=True)
        output = subprocess.check_output([repo / 'build/ziran-run', image], cwd=repo, text=True)
        lines = output.splitlines()
        self.assertEqual(len(rows), 357)
        self.assertEqual(len(lines), len(rows))
        failures = []
        for i, row in enumerate(rows):
            self.assertIn(lines[i], (f'{i}:true', f'{i}:false'))
            if lines[i] != f'{i}:true':
                failures.append(row['id'])
        # Keep this failure visible for integration. Android marks Range final,
        # whereas the shared JDK type table does not (16409 vs 16393).
        print(f'{len(rows) - len(failures)}/{len(rows)} ZX matches, failures: {failures}')
        self.assertFalse(set(failures) - {'java/awt/font/NumericShaper$Range'})
