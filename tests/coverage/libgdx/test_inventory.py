"""Integrity checks for the fixed libGDX inventory and the comparison rules."""

import unittest

import run as suite


class InventoryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        jar = suite.reference()
        cls.rows = suite.lines('java', '-cp', jar, suite.HERE / 'Inventory.java', jar)

    def test_resolving_probes_grants_no_credit(self):
        api, _ = suite.core_inventory(self.rows)
        resolved = list(suite.inventory_probes(api))
        self.assertEqual([expr for _, _, expr in resolved], [expr for _, _, expr in suite.cases()])
        self.assertTrue(all(item['status'] == 'untested' for item in api.values()))
        self.assertEqual(suite.suite_data(api, {})['results'], [])

    def test_rejects_missing_duplicate_and_replaced_ids(self):
        with self.assertRaisesRegex(ValueError, 'expected 14986'):
            suite.core_inventory(self.rows[1:])
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            suite.core_inventory([*self.rows, self.rows[0]])
        changed = self.rows[0].replace('com.badlogic.gdx.', 'com.badlogic.gdx.moved.')
        with self.assertRaisesRegex(ValueError, 'IDs changed'):
            suite.core_inventory([changed, *self.rows[1:]])

    def test_exact_text_and_long_comparisons(self):
        self.assertFalse(suite.probe_equal(suite.queue_cases.LONG, '4294967298', '4294967299', 'first()'))
        for method in ('quoteName(java.lang.String)', 'quoteValue(java.lang.Object)'):
            self.assertFalse(suite.probe_equal('com.badlogic.gdx.utils.JsonWriter$OutputType', '1.0', '1', method))
        for name in ('LongMap', 'LongMap$Keys', 'ObjectLongMap', 'ObjectLongMap$Values'):
            self.assertFalse(suite.probe_equal('com.badlogic.gdx.utils.' + name, '4294967298', '4294967299'))
        owner = 'com.badlogic.gdx.utils.LongArray'
        self.assertFalse(suite.probe_equal(owner, '9007199254740991', '9007199254740990', 'get(int)'))
        self.assertTrue(suite.probe_equal(owner, '4294967299', '4.294967299E9', 'get(int)'))
        self.assertFalse(suite.probe_equal(owner, '4294967299', '4.294967299E9', 'toString(java.lang.String)'))
        self.assertFalse(suite.probe_equal('MathUtils', '4294967298', '4294967299', 'clamp(long,long,long)'))


if __name__ == '__main__':
    unittest.main()
