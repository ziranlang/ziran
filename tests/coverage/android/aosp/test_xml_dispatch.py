from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import xml_dispatch


class XmlDispatchTest(unittest.TestCase):
    def test_abstract_receivers(self):
        with TemporaryDirectory() as tmp:
            directory = Path(tmp).resolve()
            probes = xml_dispatch.build(directory)['probes']
            ids = [key for probe in probes.values() for key in probe['ids']]
            self.assertEqual(len(ids), 125)
            self.assertEqual(len(set(ids)), 125)
            self.assertEqual({k.split('#')[0] for k in ids}, set(xml_dispatch.OWNERS))
            for probe in probes.values():
                self.assertEqual(probe['output'], 'true\n' * len(probe['ids']))
            name = next(n for n, p in probes.items() if len(p['ids']) == 32)
            wrong = list(reversed(probes[name]['ids']))
            with self.assertRaisesRegex(ValueError, 'order or descriptor'):
                xml_dispatch.check_calls(directory / 'classes', dict(name=name, ids=wrong),
                                         'javax/xml/datatype/XMLGregorianCalendar')
