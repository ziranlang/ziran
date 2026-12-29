"""Check that a damaged timing receipt cannot silently contribute IDs."""
from hashlib import sha256
import json
from pathlib import Path
from zipfile import ZipFile
import unittest

import summary


class TimingEvidence(unittest.TestCase):
    def setUp(self):
        file = summary.site_android.BENCHMARK.with_name('android-aosp-framework.json')
        self.report = json.loads(file.read_text())
        self.inventory = {key for probe in self.report['probes'].values() for key in probe['ids']}

    def check_report(self):
        return summary.check(self.report, self.inventory, 'framework')

    def test_source_fixtures_match_pinned_archives(self):
        sdk = summary.reference.sdk
        pin = sdk.load_pin()
        jar = sdk.resolve_jar(pin)
        self.assertEqual(sdk.sha256_of(jar), pin['sha256'])
        self.assertEqual(sdk.sha256_of(summary.reference.ARCHIVE), summary.reference.SHA256)
        with ZipFile(summary.reference.ARCHIVE) as archive, ZipFile(jar) as platform:
            _, values = summary.camera_keys.extract(archive, platform)
            _, versions, ids = summary.versions.extract(archive, platform)
        source, probe = summary.versions.fixture(versions, ids)
        for suite, fixtures in [('camera', summary.camera_keys.batches(values)),
                                ('versions', {summary.versions.NAME: dict(probe, source=source)})]:
            artifacts = {name + '.java': sha256(p.pop('source').encode()).hexdigest()
                         for name, p in fixtures.items()}
            if suite == 'versions':
                artifacts['classes/' + summary.versions.OWNER + '.class'] = '0' * 64
            summary.check_source_fixtures(suite, fixtures, artifacts)
            first = next(iter(fixtures.values()))
            first['output'] += 'changed'
            with self.assertRaisesRegex(ValueError, 'source fixture'):
                summary.check_source_fixtures(suite, fixtures, artifacts)

    def test_value_class_evidence(self):
        for suite, count in [('measure_units', 166), ('rs_vectors', 227), ('health_units', 169),
                             ('print_attributes', 158), ('graphics_geometry', 69), ('rfc822', 19), ('segments', 5),
                             ('text_boundaries', 3), ('splitter', 6), ('spans', 242), ('sparse_arrays', 52),
                             ('sparse_objects', 41), ('float_geometry', 157)]:
            with self.subTest(suite=suite):
                path = summary.site_android.BENCHMARK.with_name(f'android-aosp-{suite}.json')
                report = json.loads(path.read_text())
                keys = {key for probe in report['probes'].values() for key in probe['ids']}
                self.assertEqual(len(keys), count)
                self.assertEqual(summary.check(report, keys, suite), keys)
                name = next(iter(report['probes']))
                classes = ['classes/' + owner + '.class' for owner in sorted(summary.VALUE_CLASSES[suite])]
                helpers = ['aosp/graphics_geometry.py'] if suite == 'float_geometry' else []
                for key in ('aosp/value_classes.py', name + '.native', name + '.java', *classes, *helpers):
                    changed = json.loads(path.read_text())
                    del changed['artifacts'][key]
                    with self.assertRaises(ValueError):
                        summary.check(changed, keys, suite)
                report['probes'][name]['ids'].reverse()
                with self.assertRaisesRegex(ValueError, 'source fixture'):
                    summary.check(report, keys, suite)

    def test_text_utils_evidence(self):
        file = summary.site_android.BENCHMARK.with_name('android-aosp-text_utils.json')
        saved = json.loads(file.read_text())
        name = 'TextOperations'
        keys = set(saved['probes'][name]['ids'])
        self.assertEqual(len(keys), 20)
        self.assertEqual(summary.check(saved, keys, 'text_utils'), keys)
        caller = Path(__file__).with_name(name + '.java')
        self.assertEqual(saved['artifacts'][caller.name], sha256(caller.read_bytes()).hexdigest())
        for remove in ('classes/android/text/RunText.class', 'classes/libcore/util/EmptyArray.class',
                       'aosp/TextOperations.java', 'TextOperations.native'):
            changed = json.loads(file.read_text())
            del changed['artifacts'][remove]
            with self.assertRaises(ValueError):
                summary.check(changed, keys, 'text_utils')
        changed = json.loads(file.read_text())
        changed['probes'][name]['ids'].pop()
        changed['verified'] -= 1
        with self.assertRaisesRegex(ValueError, 'source fixture'):
            summary.check(changed, keys, 'text_utils')
        saved['samples_ns'][name]['native'].pop()
        with self.assertRaisesRegex(ValueError, 'timing samples'):
            summary.check(saved, keys, 'text_utils')

    def test_text_classification_evidence(self):
        file = summary.site_android.BENCHMARK.with_name('android-aosp-text_classification.json')
        saved = json.loads(file.read_text())
        name = 'TextClassification'
        keys = set(saved['probes'][name]['ids'])
        self.assertEqual(len(keys), 4)
        self.assertEqual(summary.check(saved, keys, 'text_classification'), keys)
        caller = Path(__file__).with_name(name + '.java')
        self.assertEqual(saved['artifacts'][caller.name], sha256(caller.read_bytes()).hexdigest())
        for remove in ('classes/android/text/InputType.class', 'aosp/text_utils.py',
                       'aosp/TextClassification.java', 'TextClassification.zx'):
            changed = json.loads(file.read_text())
            del changed['artifacts'][remove]
            with self.assertRaises(ValueError):
                summary.check(changed, keys, 'text_classification')
        saved['probes'][name]['output'] = saved['probes'][name]['output'].replace('false', 'true', 1)
        with self.assertRaisesRegex(ValueError, 'source fixture'):
            summary.check(saved, keys, 'text_classification')

    def test_framework(self):
        self.assertEqual(len(self.check_report()), 18)

    def test_relocated_suites_require_all_batches(self):
        file = summary.site_android.BENCHMARK.with_name('android-aosp-arithmetic.json')
        report = json.loads(file.read_text())
        for suite in ('boxed', 'heap_buffers'):
            with self.subTest(suite=suite), self.assertRaisesRegex(ValueError, f'Incomplete {suite} batches'):
                summary.check(dict(report, suite=suite), self.inventory, suite)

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
