from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import arithmetic


class AndroidArithmetic(unittest.TestCase):
    def test_java_bodies_only(self):
        cases = [dict(batch=True, api='java.lang.' + signature, expression=expression) for signature, expression in (
            ('Math.addExact(int,int)', 'Math.addExact(-5,8)'),
            ('StrictMath.floorDiv(long,int)', 'StrictMath.floorDiv(-7L,2)'),
            ('Math.ceil(double)', 'Math.ceil(0.5)'))]
        with TemporaryDirectory() as tmp:
            directory = Path(tmp)
            probe = arithmetic.build(directory, cases)['probes']['Arithmetic0']
            self.assertEqual(probe['output'], '3\n-4\n')
            self.assertEqual(probe['ids'], ['java/lang/Math#addExact(II)I', 'java/lang/StrictMath#floorDiv(JI)J'])
            for owner in arithmetic.OWNERS:
                self.assertFalse((directory / 'patch' / (owner + '.class')).exists())
                self.assertTrue((directory / 'patch' / (arithmetic.relocate(owner) + '.class')).is_file())
            for folder in ('sdk', 'classes'):
                self.assertTrue((directory / folder / 'Arithmetic0.class').is_file())
