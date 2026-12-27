"""Exercise the archive checks on measured samples without launching any timing runs."""
import json
from pathlib import Path
import unittest

import verify


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        self.report = json.loads(Path(__file__).with_name('executable-probes.json').read_text())

    def test_recorded_samples(self):
        verify.check_samples(self.report)

    def test_missing_round(self):
        self.report['samples_ns']['java-zx'].pop()
        with self.assertRaisesRegex(ValueError, 'six positive'):
            verify.check_samples(self.report)

    def test_incorrect_median(self):
        self.report['median_ns']['libgdx-jvm'] += 1
        with self.assertRaisesRegex(ValueError, 'median'):
            verify.check_samples(self.report)

    def test_missing_engine(self):
        del self.report['samples_ns']['typescript-zx']
        with self.assertRaisesRegex(ValueError, 'exactly'):
            verify.check_samples(self.report)

    def test_incomplete_scope(self):
        with self.assertRaisesRegex(ValueError, 'cases'):
            verify.check_report(self.report, 'executable-probes', self.report['scope'],
                                self.report['cases'] + 1, self.report['inputs'], self.report['java'])


if __name__ == '__main__':
    unittest.main()
