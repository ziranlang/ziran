import json
import unittest
import site_numerics as reports


class NumericalCoverage(unittest.TestCase):
    def setUp(self):
        self.data = json.loads(reports.ASSET.read_bytes())

    def test_complete(self):
        rows = reports.validate(self.data)
        self.assertEqual(sum(sum(entries.values()) for entries in rows.values()), 262910)

    def test_missing_suite(self):
        del self.data['results']['blas']
        with self.assertRaises(ValueError):
            reports.validate(self.data)

    def test_missing_comparisons(self):
        self.data['results']['libm']['sin'] -= 1
        with self.assertRaises(ValueError):
            reports.validate(self.data)

    def test_missing_transitive_input(self):
        del self.data['inputs']['modules/math/digits.h']
        with self.assertRaises(ValueError):
            reports.validate(self.data)

    def test_stale_probe(self):
        self.data['inputs']['tests/coverage/numerics/probe.c'] = 'stale'
        with self.assertRaises(ValueError):
            reports.validate(self.data)
