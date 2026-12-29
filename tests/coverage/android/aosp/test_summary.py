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

    def test_utility_patch_isolation(self):
        file = summary.site_android.BENCHMARK.with_name('android-aosp-utilities.json')
        report = json.loads(file.read_text())
        keys = {key for probe in report['probes'].values() for key in probe['ids']}
        self.assertEqual(summary.check(report, keys, 'utilities'), keys)
        artifacts = report['artifacts']
        arrays = 'patch/arrays/java/util/Arrays.class'
        for dependency in ('android/compat/Compatibility', 'dalvik/system/VMRuntime'):
            with self.subTest(dependency=dependency):
                extra = {'patch/arrays/' + dependency + '.class': artifacts[arrays]}
                with self.assertRaisesRegex(ValueError, 'Compile-only'):
                    summary.check(dict(report, artifacts={**artifacts, **extra}), keys, 'utilities')
        artifacts['patch/utilities/java/util/Arrays.class'] = artifacts.pop(arrays)
        with self.assertRaisesRegex(ValueError, 'hashes'):
            summary.check(report, keys, 'utilities')

    def test_dispatch_contract_and_class_origin(self):
        path = summary.site_android.BENCHMARK.with_name('android-aosp-boot_dispatch.json')
        report = json.loads(path.read_text())
        ids = {key for probe in report['probes'].values() for key in probe['ids']}
        self.assertEqual(len(ids), 107)
        self.assertEqual(summary.check(report, ids, 'boot_dispatch'), ids)
        for change in [dict(modules=['java.xml']), dict(profile='android-37.0')]:
            with self.assertRaises(ValueError):
                summary.check(dict(report, **change), ids, 'boot_dispatch')
        name = next(iter(report['probes']))
        probe = report['probes'][name]
        probe['ids'].reverse()
        with self.assertRaisesRegex(ValueError, 'method order'):
            summary.check(report, ids, 'boot_dispatch')
        probe['ids'].reverse()
        artifacts = report['artifacts']
        for key in [name + '.java', 'patch/java/util/Iterator.class', 'callbacks/dispatch_reference.py']:
            with self.subTest(key=key), self.assertRaises(ValueError):
                summary.check(dict(report, artifacts={k: v for k, v in artifacts.items() if k != key}),
                              ids, 'boot_dispatch')
