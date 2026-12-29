"""Selection boundaries for the strict cross-engine Test262 profile."""

import unittest

from corpus import javascript, javascript_case


class StrictAssertions(unittest.TestCase):
    name = 'test/language/example.js'

    def source(self, body, metadata=''):
        return f'/*---\ndescription: example\n{metadata}\n---*/\n{body}'

    def test_same_value_keeps_the_compact_inventory_path(self):
        source = self.source('assert.sameValue(NaN, NaN);')
        self.assertEqual(javascript_case(self.name, source), {})
        self.assertIsNone(javascript(self.name, source))

    def test_other_assertions_require_the_counted_harness(self):
        for body in ('assert(true);', 'assert.notSameValue(-0, 0);',
                     'assert.throws(TypeError, () => Object.getPrototypeOf(null));',
                     'assert.compareArray([NaN], [NaN]);',
                     'assert.sameValue(1, 1); assert (true);'):
            with self.subTest(body=body):
                source = self.source(body)
                self.assertEqual(javascript_case(self.name, source),
                                 {'includes': [], 'strict': True, 'async': False})
                self.assertIsNotNone(javascript(self.name, source))

    def test_explicit_helpers_keep_order_and_use_the_counted_harness(self):
        cases = [
            ('propertyHelper.js', 'verifyProperty(o, "x", {value: 2});'),
            ('isConstructor.js', 'assert.sameValue(isConstructor(Array), true);'),
            ('testTypedArray.js, compareArray.js',
             'testWithTypedArrayConstructors(T => assert.compareArray(new T(), []));'),
        ]
        for names, body in cases:
            with self.subTest(names=names):
                source = self.source(body, f'includes: [{names}]')
                self.assertEqual(javascript_case(self.name, source),
                                 {'includes': names.split(', '), 'strict': True, 'async': False})
                self.assertIsNotNone(javascript(self.name, source))

    def test_unavailable_or_ambiguous_helpers_stay_excluded(self):
        for metadata in ('includes: [propertyHelper.js, unknown.js]',
                         'includes: [../propertyHelper.js]', 'includes: [compareArray.js]\nflags: [async]',
                         'includes: [compareArray.js]\nincludes: [propertyHelper.js]',
                         'includes:\n  - unknown.js'):
            source = self.source('assert.sameValue(1, 1);', metadata)
            self.assertIsInstance(javascript_case(self.name, source), str)
        self.assertIsInstance(javascript_case(self.name, self.source('verifyProperty(o, "x", {});')), str)

    def test_unsupported_cases_stay_excluded(self):
        for body in ('void 0;', 'assert(true); assert.other();', 'const a = assert;',
                     'assert(this);', 'assert($DONE());', 'assert(eval("true"));'):
            with self.subTest(body=body):
                self.assertIsInstance(javascript_case(self.name, self.source(body)), str)
        for metadata in ('flags: [async]', 'includes: [asyncHelpers.js]',
                         'negative:\n  phase: runtime\n  type: TypeError'):
            source = self.source('assert(true);', metadata)
            self.assertIsInstance(javascript_case(self.name, source), str)
        for name in ('test/language/a_FIXTURE.js', 'test/intl402/a.js'):
            self.assertIsInstance(javascript_case(name, self.source('assert(true);')), str)


if __name__ == '__main__':
    unittest.main()
