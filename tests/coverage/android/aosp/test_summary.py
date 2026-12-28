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

    def test_library_module_origin(self):
        file = summary.site_android.BENCHMARK.with_name('android-aosp-libraries.json')
        report = json.loads(file.read_text())
        keys = {key for probe in report['probes'].values() for key in probe['ids']}
        self.assertEqual(summary.check(report, keys, 'libraries'), keys)
        with self.assertRaisesRegex(ValueError, "modules"):
            summary.check(dict(report, modules=["java.base"]), keys, "libraries")
        artifacts = report['artifacts']
        owner = 'org/xml/sax/SAXException.class'
        artifacts['patch/java.sql/' + owner] = artifacts.pop('patch/java.xml/' + owner)
        with self.assertRaisesRegex(ValueError, 'hashes'):
            summary.check(report, keys, 'libraries')
