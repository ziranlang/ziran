"""Check that a damaged timing receipt cannot silently contribute IDs."""
import json
import unittest

import summary


class TimingEvidence(unittest.TestCase):
    def setUp(self):
        file = summary.site_android.BENCHMARK.with_name('android-aosp-framework.json')
        self.report = json.loads(file.read_text())
        self.inventory = {key for probe in self.report['probes'].values() for key in probe['ids']}

    def check_report(self):
        return summary.check(self.report, self.inventory, 'framework')

    def test_framework(self):
        self.assertEqual(len(self.check_report()), 18)

    def test_sample_count(self):
        self.report['samples_ns']['PackedColor']['portable'].pop()
        with self.assertRaisesRegex(ValueError, 'timing samples'):
            self.check_report()

    def test_repeated_member(self):
        keys = self.report['probes']['PackedColor']['ids']
        keys[0] = keys[1]
        with self.assertRaisesRegex(ValueError, 'duplicate'):
            self.check_report()

    def test_output_drift(self):
        probe = self.report['probes']['ViewSizing']
        probe['output'] = probe['output'].replace('AT_MOST', 'EXACTLY')
        with self.assertRaisesRegex(ValueError, 'Reference'):
            self.check_report()

    def test_missing_class(self):
        del self.report['artifacts']['classes/android/view/View$MeasureSpec.class']
        with self.assertRaisesRegex(ValueError, 'hashes'):
            self.check_report()
