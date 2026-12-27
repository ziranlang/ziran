"""Exercise declaration matching against the Gradle-selected AndroidX binaries."""
import json
from pathlib import Path
import sys
import unittest

import resolve

artifacts = None


class AndroidXTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not artifacts:
            raise unittest.SkipTest("Supply the Gradle runtime manifest to test_resolve.py")
        libs, classes = resolve.index(artifacts)
        cls.scope = 'androidx/compose/runtime/ProduceStateScope'
        cls.tables = resolve.declarations(libs, classes, [cls.scope])

    def test_inherited_write(self):
        signature = 'setValue(Ljava/lang/Object;)V'
        self.assertEqual(resolve.lookup(self.tables, self.scope, signature),
                         {'androidx/compose/runtime/MutableState#' + signature})
        self.assertFalse(resolve.lookup(self.tables, self.scope, 'setValue(I)V'))

    def test_missing_dependency(self):
        trimmed = [row for row in artifacts if not row['id'].startswith('androidx.compose.runtime:runtime-android:')]
        libs, classes = resolve.index(trimmed)
        self.assertNotIn(self.scope, classes)
        self.assertFalse(resolve.declarations(libs, classes, [self.scope]))

    def test_conflicting_modules(self):
        entry = next(row for row in artifacts if row['id'].startswith('androidx.compose.runtime:runtime-android:'))
        other = next(row for row in artifacts if row['id'].startswith('androidx.compose.material3:'))
        with self.assertRaisesRegex(ValueError, 'Duplicate runtime module'):
            resolve.index([entry, dict(other, id=entry['id'])])


if __name__ == '__main__':
    artifacts = json.loads(Path(sys.argv.pop(1)).read_text())
    unittest.main()
