"""Keep the Windows report tied to real, individually checked observations."""

from functools import partial
import json
import unittest

import site_coverage as site
import site_windows as windows


class WindowsPage(unittest.TestCase):
    def setUp(self):
        self.report = json.loads(windows.REPORT.read_text())

    def test_every_case_is_rendered(self):
        report = windows.read_report()
        page = windows.content(report, partial(site.scorecard, reference=''))
        self.assertIn(f"{report['verified']} passed, {report['failed']} failing, "
                      f"{report['untested']:,} untested", page)
        for row in report['results']:
            for name, value in row['expected'].items():
                self.assertIn(f'{name} {value}', page)

    def test_duplicate_cannot_replace_another_import(self):
        self.report['results'][-1] = self.report['results'][0]
        with self.assertRaisesRegex(ValueError, 'Unexpected Windows evidence'):
            windows.validate(self.report)

    def test_failing_backend_cannot_be_published_as_passing(self):
        self.report['results'][0]['backends']['native']['observations']['graphics_object'] = '0'
        with self.assertRaisesRegex(ValueError, 'Inconsistent Windows observations'):
            windows.validate(self.report)

    def test_unmeasured_names_stay_untested(self):
        self.report['untested'] -= 1
        self.report['verified'] += 1
        with self.assertRaisesRegex(ValueError, 'counts disagree'):
            windows.validate(self.report)

    def test_missing_import_evidence(self):
        self.report['imports'].remove('libmsvcrt.a:memmove')
        with self.assertRaisesRegex(ValueError, 'Incomplete Windows import'):
            windows.validate(self.report)

    def test_changed_wine_recording(self):
        self.report['inputs']['tests/coverage/compatibility/windows-msvcrt-wine.txt'] = ''
        with self.assertRaisesRegex(ValueError, 'different windows-msvcrt-wine.txt'):
            windows.validate(self.report)

    def test_extended_probe_is_bound_to_its_inputs(self):
        for name in ('windows-extended-wine.txt', 'windows-crt.h', 'windows-imports.h'):
            key = 'tests/coverage/compatibility/' + name
            original = self.report['inputs'][key]
            self.report['inputs'][key] = ''
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'different ' + name):
                windows.validate(self.report)
            self.report['inputs'][key] = original

    def test_cannot_replace_wine_expectation_with_executor_output(self):
        row = next(r for r in self.report['results'] if r['id'] == 'libmsvcrt.a:iswprint')
        row['expected']['iswprint'] = '0000 0000 ffff ffff ffff ffff ffff 7fff'
        with self.assertRaisesRegex(ValueError, 'Unexpected Windows evidence'):
            windows.validate(self.report)

    def test_changed_probe_requires_remeasurement(self):
        self.report['inputs']['tests/coverage/compatibility/windows-cases.c'] = ''
        with self.assertRaisesRegex(ValueError, 'different windows-cases.c'):
            windows.validate(self.report)


if __name__ == '__main__':
    unittest.main()
