"""Integrity checks for the fixed libGDX inventory and the comparison rules."""

from pathlib import Path
import re
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import run as suite


class InventoryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        jar = suite.reference()
        cls.rows = suite.lines('java', '-cp', jar, suite.HERE / 'Inventory.java', jar)

    def test_resolving_probes_grants_no_credit(self):
        api, _ = suite.core_inventory(self.rows)
        resolved = list(suite.inventory_probes(api))
        self.assertEqual(set(api), {suite.probe_key(owner, method) for owner, method, _ in resolved})
        self.assertEqual([expr for _, _, expr in resolved], [expr for _, _, expr in suite.cases()])
        self.assertTrue(all(item['status'] == 'untested' for item in api.values()))
        self.assertEqual(suite.suite_data(api, {})['results'], [])

    def test_type_rows_require_their_own_runtime_contract(self):
        api, _ = suite.core_inventory(self.rows)
        owner, tag, expr = next(suite.type_cases.cases())
        key = suite.probe_key(owner, tag)
        self.assertEqual(key, owner)
        self.assertNotEqual(suite.probe_key(owner, 'values()'), key)
        for invalid in [(owner, tag, 'true'), (suite.type_cases.REFLECT, tag, expr),
                        (owner, tag, owner + '.class')]:
            with self.subTest(invalid=invalid), patch.object(suite, 'cases', return_value=[invalid]):
                with self.assertRaisesRegex(ValueError, 'Untested libGDX type'):
                    list(suite.inventory_probes(api))
        self.assertTrue(all(row['status'] == 'untested' for row in api.values()))

    def java_calls(self, source):
        # Recover the original expressions independently from the generated
        # dispatch. Verify the complete body for each slot, not just its label.
        sections = source.read_text().split('class ProbeBlock')[1:]
        for section, block in zip(sections, suite.probe_blocks(), strict=True):
            helpers = ''.join(suite.client_helpers('java', block))
            bodies = dict(re.findall(r'^static Object (\w+\(\)) *\{(.*)\}$', helpers, re.M))
            dispatch = {}
            for part in section.split('static Object observe')[1:]:
                method = part.partition('(')[0]
                for slot, body, expr in re.findall(r'^case (\d+): \{(.*)\} // (\w+\(\))$', part, re.M):
                    call = f'observe{method}({slot})'
                    self.assertNotIn(call, dispatch)
                    self.assertEqual(body, bodies[expr])
                    dispatch[call] = expr
            executed = set()
            for call in re.findall(r'^System\.out\.println\((.*)\);$', section, re.M):
                if call in dispatch:
                    executed.add(call)
                    call = dispatch[call]
                yield f'System.out.println({call});'
            self.assertEqual(executed, dispatch.keys())

    def test_java_probe_methods_preserve_repetition_and_typed_calls(self):
        helpers = ('static Object sample() { return 3; }\n'
                   'static int count() { return 9; }\n')
        source, calls = suite.java_probe_methods(helpers, ['sample()', 'count()', 'sample()'])
        self.assertIn('static int count() { return 9; }', source)
        self.assertEqual(calls, ['observe0(0)', 'count()', 'observe0(0)'])
        with self.assertRaisesRegex(ValueError, 'Duplicate Java helper'):
            suite.java_probe_methods(helpers + helpers, ['sample()'])

    def test_aggregate_clients_keep_every_expression_in_order(self):
        probes = list(suite.cases())
        with TemporaryDirectory() as directory:
            # A guarded command snapshots every existing file. In particular,
            # javap must never see the shared bindings and traces mid-write.
            run_lines = suite.lines

            def before_generation(*args, **kwargs):
                self.assertEqual(list(Path(directory).iterdir()), [])
                return run_lines(*args, **kwargs)

            with patch.object(suite, 'lines', side_effect=before_generation):
                java, ts = suite.client_sources(directory, probes)
            for source, prefix, convert in [(java, 'System.out.println(', str),
                                            (ts, 'print(', suite.ts_expression)]:
                with self.subTest(source=source.name):
                    if source == java:
                        calls = list(self.java_calls(source))
                    else:
                        with source.open() as lines:
                            calls = [line.rstrip() for line in lines if line.startswith(prefix)]
                    self.assertEqual(len(calls), len(probes))
                    for call, (_, _, expr) in zip(calls, probes, strict=True):
                        self.assertEqual(call, f'{prefix}{convert(expr)});')
            with self.assertRaisesRegex(ValueError, 'probe order'):
                suite.client_sources(directory, probes[1:])

    def test_rejects_missing_duplicate_and_replaced_ids(self):
        with self.assertRaisesRegex(ValueError, 'expected 14986'):
            suite.core_inventory(self.rows[1:])
        with self.assertRaisesRegex(ValueError, 'Duplicate'):
            suite.core_inventory([*self.rows, self.rows[0]])
        changed = self.rows[0].replace('com.badlogic.gdx.', 'com.badlogic.gdx.moved.')
        with self.assertRaisesRegex(ValueError, 'IDs changed'):
            suite.core_inventory([changed, *self.rows[1:]])

    def test_integer_observations_never_use_float_tolerance(self):
        for owner, method in [('com.badlogic.gdx.utils.IntArray', 'get(int)'),
                              ('com.badlogic.gdx.math.MathUtils', 'nextPowerOfTwo(int)'),
                              ('com.badlogic.gdx.graphics.GL30', 'GL_INVALID_INDEX'),
                              ('com.badlogic.gdx.utils.Array', 'removeIndex(int)')]:
            with self.subTest(owner=owner, method=method):
                self.assertFalse(suite.probe_equal(owner, '16777217', '16777216', method))
                self.assertFalse(suite.probe_equal(owner, '-2147483647', '-2147483648', method))
                self.assertFalse(suite.probe_equal(owner, '0.0000001', '0', method))
                self.assertTrue(suite.probe_equal(owner, '1.6777216e7', '16777216', method))
        self.assertTrue(suite.probe_equal('Vector2', '1.0000001', '1.0', 'len()'))

    def test_numeric_text_retains_its_spelling(self):
        for owner, method in [('com.badlogic.gdx.utils.CharArray', 'append(int,int)'),
                              ('com.badlogic.gdx.utils.CharArray', 'appendWithSeparators(java.lang.Iterable,java.lang.String)'),
                              (suite.json_cases.OWNER, 'asString()'),
                              (suite.json_cases.OWNER, 'set(long,java.lang.String)'),
                              (suite.xml_cases.OWNER, 'get(java.lang.String)'),
                              (suite.xml_cases.OWNER, 'getAttribute(java.lang.String)')]:
            with self.subTest(method=method):
                self.assertFalse(suite.probe_equal(owner, '42', '0042', method))
                self.assertFalse(suite.probe_equal(owner, '1.25', '1.2500', method))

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
