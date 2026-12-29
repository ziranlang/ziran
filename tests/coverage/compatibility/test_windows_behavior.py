"""Exercise scoring guardrails using the measured Win32 calls."""

import json
import unittest

import windows_behavior as windows


class WindowsBehavior(unittest.TestCase):
    def setUp(self):
        report = json.loads((windows.ROOT / 'tests/benchmarks/coverage/windows.json').read_text())
        self.saved = report['results']
        self.expected = windows.reference()
        self.symbols = list(self.expected)
        self.outputs = {
            backend: {key: value for row in report['results']
                      for key, value in row['backends'][backend]['observations'].items()}
            for backend in windows.BACKENDS
        }

    def test_multiple_assertions_and_backends_count_once(self):
        rows = windows.compare(self.symbols, self.expected, self.outputs)
        self.assertEqual(len(rows), 129)
        self.assertEqual(rows, self.saved)
        self.assertLessEqual({row['id'] for row in rows if row['status'] == 'fail'},
                             {'libmsvcrt.a:iswprint'})

    def test_only_known_difference_is_horizontal_tab(self):
        expected = self.expected['libmsvcrt.a:iswprint']['iswprint']
        masks = expected.split()
        masks[0] = f'{int(masks[0], 16) & ~(1 << 9):04x}'
        for backend, output in self.outputs.items():
            with self.subTest(backend=backend):
                self.assertIn(output['iswprint'], (expected, ' '.join(masks)))

    def added_failures(self):
        rows = windows.compare(self.symbols, self.expected, self.outputs)
        passing = {row['id'] for row in self.saved if row['status'] == 'pass'}
        return [row['id'] for row in rows if row['status'] == 'fail' and row['id'] in passing]

    def test_single_ascii_bit_fails_one_import(self):
        value = self.outputs['zx']['iswdigit'].split()
        value[3] = '03fe'
        self.outputs['zx']['iswdigit'] = ' '.join(value)
        self.assertEqual(self.added_failures(), ['libmsvcrt.a:iswdigit'])

    def test_factory_dimensions_matter(self):
        self.outputs['portable']['CoCreateInstance'] = '00000000 3 7 80004002 1'
        self.assertEqual(self.added_failures(), ['libole32.a:CoCreateInstance'])

    def test_mismatch_fails_only_the_affected_symbol(self):
        self.outputs['portable']['reflection_inverse'] = '0 250 500 0 4000 1500'
        self.assertEqual(self.added_failures(), ['libd2d1.a:D2D1InvertMatrix'])

    def test_missing_backend_or_observation_is_an_error(self):
        del self.outputs['native']['graphics_object']
        with self.assertRaisesRegex(ValueError, 'graphics_object'):
            windows.compare(self.symbols, self.expected, self.outputs)
        del self.outputs['native']
        with self.assertRaisesRegex(ValueError, 'Incomplete'):
            windows.compare(self.symbols, self.expected, self.outputs)

    def test_reject_duplicate_observations(self):
        with self.assertRaisesRegex(ValueError, 'Invalid'):
            windows.observations('graphics_object 1\ngraphics_object 1\n')

    def test_same_function_in_wrong_archive_does_not_count(self):
        self.symbols[0] = 'libdwrite.a:D2D1CreateFactory'
        with self.assertRaisesRegex(ValueError, 'inventory symbol'):
            windows.compare(self.symbols, self.expected, self.outputs)

    def test_corrupt_padding_fails_only_strncpy(self):
        self.outputs['native']['strncpy'] = '1 65 120 121 0 69 70 71 0'
        self.assertEqual(self.added_failures(), ['libmsvcrt.a:strncpy'])

    def test_wrong_dll_does_not_count(self):
        with self.assertRaisesRegex(ValueError, 'libdwrite.a:DWriteCreateFactory'):
            windows.check_imports('DLL Name: d2d1.dll\n  00011260  0 DWriteCreateFactory\n')


if __name__ == '__main__':
    unittest.main()
