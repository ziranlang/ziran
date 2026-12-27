import unittest

from intersection import intersect


class IntersectionTest(unittest.TestCase):
    def setUp(self):
        self.name = 'android/app/Dialog#show()V'
        self.alias = 'android/app/DatePickerDialog#show()V'
        candidates = {self.name: [self.name], self.alias: [self.name]}
        self.app = dict(classes_sha256='classes', references={self.name: ['A'], self.alias: ['B']},
                        platforms={'android-36': dict(candidates=candidates.copy()),
                                   'android-37.0': dict(sha256='jar', candidates=candidates.copy())})
        self.report = dict(pin=dict(platform='android-37.0', sha256='jar'),
                           measurement=dict(capture_sha256='run'),
                           results=[dict(id=self.name, status='untested', kind='method')])

    def test_inherited_members_count_once(self):
        result = intersect(self.app, self.report)
        self.assertEqual(result['counts'], {'untested': 1})
        self.assertEqual(result['results'][0]['users'], ['A', 'B'])
        self.assertEqual(result['packages'], {'android/app': {'untested': 1}})

    def test_ambiguous_or_different_members_do_not_count(self):
        self.app['platforms']['android-36']['candidates'][self.alias] = []
        self.app['platforms']['android-37.0']['candidates'][self.name] = [self.name, self.alias]
        result = intersect(self.app, self.report)
        self.assertEqual(result['counts'], {})
        self.assertEqual(set(result['unresolved']), {self.name, self.alias})

    def test_mismatched_jar_is_rejected(self):
        self.report['pin']['sha256'] = 'other'
        with self.assertRaises(ValueError):
            intersect(self.app, self.report)


if __name__ == '__main__':
    unittest.main()
