from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import blocks


class UnicodeBlocks(unittest.TestCase):
    def test_android_fields(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            probes = blocks.build(root)['probes']
            keys = [key for probe in probes.values() for key in probe['ids']]
            self.assertEqual(len(keys), len(set(keys)))
            self.assertEqual(len(keys), 692)
            self.assertFalse((root / 'patch/java/lang/Character.class').exists())
            observed = {key: value for probe in probes.values()
                        for key, value in zip(probe['ids'], probe['output'].splitlines(), strict=True)}
            self.assertEqual(observed[blocks.field_id(blocks.BLOCK, 'TODHRI')], 'TODHRI')
            self.assertEqual(observed[blocks.field_id(blocks.ICU, 'PRIVATE_USE')], 'PRIVATE_USE_AREA/78')
            self.assertEqual(observed[blocks.field_id(blocks.ICU, 'CYRILLIC_SUPPLEMENTARY')],
                             'CYRILLIC_SUPPLEMENTARY/97')
            self.assertEqual(observed[blocks.field_id(blocks.ICU, 'CYRILLIC_SUPPLEMENT')], 'CYRILLIC_SUPPLEMENT/97')
            self.assertEqual(probes['BlockMethods']['output'], 'TODHRI\ntrue/false\n-1\n')
