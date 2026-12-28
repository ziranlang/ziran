from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import boot_types


class BootTypesTest(unittest.TestCase):
    def test_source_patch(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            report = boot_types.build(root)
            probe = report['probes']['BootTypes']
            self.assertEqual(len(set(probe['ids'])), 60)
            self.assertIn('java/util/concurrent/ConcurrentHashMap$KeySetView', probe['ids'])
            self.assertEqual(probe['output'].splitlines(), [f'{i}:true' for i in range(60)])
            for owner in boot_types.SUPPORT:
                self.assertTrue((root / 'patch' / (owner + '.class')).is_file())
            log = (root / 'BootTypes.log').read_text().splitlines()
            with self.assertRaisesRegex(ValueError, 'origin'):
                boot_types.verify(probe['output'], [s for s in log if ' java.util.Map source:' not in s], root / 'patch')
            with self.assertRaisesRegex(ValueError, 'identity'):
                boot_types.verify(probe['output'].replace('0:true', '0:false', 1), log, root / 'patch')
