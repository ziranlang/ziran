from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import boot_dispatch


class BootDispatchTest(unittest.TestCase):
    def test_interface_receivers(self):
        with TemporaryDirectory() as tmp:
            directory = Path(tmp)
            probes = boot_dispatch.build(directory)['probes']
            ids = [key for probe in probes.values() for key in probe['ids']]
            self.assertEqual(len(ids), 107)
            self.assertEqual(len(set(ids)), 107)
            self.assertEqual({key.split('#')[0] for key in ids}, set(boot_dispatch.OWNERS))
            self.assertIn('java/util/List#remove(I)Ljava/lang/Object;', ids)
            self.assertIn('java/util/List#remove(Ljava/lang/Object;)Z', ids)
            self.assertIn('java/nio/file/Path#resolve(Ljava/lang/String;)Ljava/nio/file/Path;', ids)
            for probe in probes.values():
                self.assertEqual(probe['output'], 'true\n' * len(probe['ids']))
            # A different overload in the expected sequence must fail even
            # though the class file contains both calls.
            name = next(n for n, p in probes.items() if p['ids'][0].startswith('java/util/List#'))
            wrong = list(reversed(probes[name]['ids']))
            with self.assertRaisesRegex(ValueError, 'order or descriptor'):
                boot_dispatch.dispatch_reference.check_calls(directory / 'classes', [dict(name=name, ids=wrong)])
