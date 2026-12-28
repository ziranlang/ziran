from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import boxed


class AndroidWrappers(unittest.TestCase):
    def test_boxing_and_decode(self):
        cases = [dict(batch=True, api='java.lang.' + api, expression=expression) for api, expression in (
            ('Integer.Integer(int)', 'new Integer(42).intValue()'),
            ('Integer.decode(java.lang.String)', 'Integer.decode("-0x2a").intValue()'),
            ('Byte.decode(java.lang.String)', 'Byte.decode("010").intValue()'),
            ('Short.decode(java.lang.String)', 'Short.decode("#7fff").intValue()'),
            ('Long.parseUnsignedLong(java.lang.String)', 'Long.parseUnsignedLong("18446744073709551615")'),
            ('Boolean.valueOf(java.lang.String)', 'Boolean.valueOf("TrUe").booleanValue()'))]
        with TemporaryDirectory() as tmp:
            directory = Path(tmp).resolve()
            probe = boxed.build(directory, cases)['probes']['Boxed0']
            self.assertEqual(probe['output'], '42\n-42\n8\n32767\n-1\ntrue\n')
            self.assertEqual(probe['ids'][0], 'java/lang/Integer#<init>(I)V')
            for owner in boxed.OWNERS:
                self.assertFalse((directory / 'patch' / (owner + '.class')).exists())
                self.assertTrue((directory / 'patch' / (boxed.relocate(owner) + '.class')).is_file())

    def test_relocation_keeps_literals(self):
        self.assertEqual(boxed.relocate('Integer.getInteger("java.lang.Integer")'),
                         'AndroidInteger.getInteger("java.lang.Integer")')
