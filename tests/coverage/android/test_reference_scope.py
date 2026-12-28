"""Check the pinned jar's stub classification independently of passing credit."""
from collections import Counter
import unittest
from zipfile import ZipFile

import constants
import reference_scope
import run


class ReferenceScopeTest(unittest.TestCase):
    def test_all_method_ids(self):
        jar = run.resolve_jar(run.load_pin())
        methods = reference_scope.classify()
        self.assertEqual(set(methods), {row['id'] for row in constants.inventory(jar)
                                        if row['kind'] in ('method', 'constructor')})
        self.assertEqual(Counter(methods.values()), {
            'stub_constructor': 5645, 'stub_method': 46799, 'abstract': 6289,
            'native': 1223, 'other_code': 330,
        })
        for key, kind in methods.items():
            if kind == 'other_code':
                owner, member = key.split('#')
                self.assertIn(member, (f'values()[L{owner};', f'valueOf(Ljava/lang/String;)L{owner};'))

    def test_exception_message_matters(self):
        entry = 'android/graphics/Color.class'
        key = 'android/graphics/Color#red(I)I'
        with ZipFile(run.resolve_jar(run.load_pin())) as jar:
            data = jar.read(entry)
        self.assertEqual(dict(reference_scope.bodies(data, entry))[key], 'stub_method')
        changed = data.replace(b'Stub!', b'Other')
        self.assertEqual(dict(reference_scope.bodies(changed, entry))[key], 'other_code')


if __name__ == '__main__':
    unittest.main()
