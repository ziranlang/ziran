"""Check capture rejection without running a timing suite."""
import unittest

from page_inputs import changes


class InputChecks(unittest.TestCase):
    def setUp(self):
        self.before = dict(suite='love', target='linux', host='omega',
                           files={'app': 'a', 'sdk': 'b', 'harness': 'c'})

    def test_only_input_bytes_matter_on_same_host(self):
        after = dict(self.before, revisions={'root': 'another commit'}, load=[1, 2, 3])
        self.assertEqual(changes(self.before, after), [])

    def test_detect_new_removed_and_changed_inputs(self):
        after = dict(self.before, files={'sdk': 'd', 'added': 'e', 'harness': 'c'})
        self.assertEqual(changes(self.before, after), ['added', 'app', 'sdk'])

    def test_reject_unrelated_and_empty_manifests(self):
        for key, value in [('suite', 'cui'), ('host', 'alpha'), ('target', 'wine'), ('files', {})]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                changes(self.before, dict(self.before, **{key: value}))


if __name__ == '__main__':
    unittest.main()
