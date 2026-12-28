from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import framework_dispatch


class FrameworkDispatchTest(unittest.TestCase):
    def test_framework_subclasses(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = framework_dispatch.build(root)['probes']
            ids = [key for probe in probes.values() for key in probe['ids']]
            self.assertEqual(len(ids), 418)
            self.assertEqual(len(set(ids)), 418)
            self.assertEqual(len(probes), 22)
            self.assertEqual({k.split('#')[0] for k in ids}, set(framework_dispatch.OWNERS))
            for probe in probes.values():
                self.assertEqual(probe['output'], 'true\n' * len(probe['ids']))
            name = next(iter(probes))
            wrong = list(reversed(probes[name]['ids']))
            with self.assertRaisesRegex(ValueError, 'order or descriptor'):
                framework_dispatch.check_calls(root / 'classes', dict(name=name, ids=wrong),
                                               framework_dispatch.OWNERS[0])
