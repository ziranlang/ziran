from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

import blocks


class UnicodeBlocks(unittest.TestCase):
    def test_android_fields(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            probes = blocks.build(root)['probes']
            keys = [key for probe in probes.values() for key in probe['ids']]
            lines = [line for probe in probes.values() for line in probe['output'].splitlines()]
            self.assertEqual(len(keys), len(set(keys)))
            self.assertEqual(len(keys), 328)
            self.assertEqual(lines, blocks.names())
            self.assertEqual(keys, list(map(blocks.field_id, lines)))
            self.assertFalse((root / 'patch/java/lang/Character.class').exists())
            with ZipFile(blocks.sdk.resolve_jar(blocks.sdk.load_pin())) as jar:
                public = blocks.fields(jar.read(blocks.BLOCK + '.class'))
            self.assertEqual(len(public - set(lines)), 11)
            self.assertIn('TODHRI', public - set(lines))
