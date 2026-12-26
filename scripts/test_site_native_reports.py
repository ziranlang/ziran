"""Check the platform cards and their detail pages against measured evidence."""

from functools import partial
import json
import re
from statistics import median
import subprocess
import tempfile
import unittest
from unittest.mock import Mock

import site_compatibility as compatibility
import site_coverage as site
import site_ndk
import site_windows


class NativeReports(unittest.TestCase):
    def test_both_views_use_the_measured_outcomes(self):
        adapters = {'android-ndk': site_ndk, 'windows': site_windows}
        seen = set()
        for key, label, total, scope, reference in compatibility.platform_inventories():
            if key not in adapters:
                continue
            with self.subTest(platform=key):
                report = adapters[key].read_report()
                counts = [report[k] for k in ('verified', 'failed', 'untested')]
                self.assertEqual(sum(counts), total)
                page = Mock()
                card = compatibility.native_report(
                    key, label, total, scope, card=site.catalog_card,
                    tag=site.reference_tag_anchor(key, reference[1], reference[0]),
                    scorecard=partial(site.scorecard, reference=site.card_reference(label, *reference)),
                    page=page)
                page.assert_called_once()
                self.assertEqual(page.call_args.args[0], key)
                self.assertIn(f'href="/coverage/{key}"', card)
                for markup in (card, page.call_args.args[3]):
                    values = re.findall(r'<strong>([\d,]+)</strong>', markup)
                    self.assertEqual(values[:3], [f'{n:,}' for n in counts])
                seen.add(key)
        self.assertEqual(seen, adapters.keys())

    def test_ndk_timings_match_the_reported_program_and_cases(self):
        report = site_ndk.read_report()
        path = site_ndk.ROOT / 'tests/benchmarks/coverage/android-ndk.json'
        benchmark = json.loads(path.read_text())
        rows = report.pop('results')
        self.assertEqual({key: benchmark[key] for key in report}, report)
        self.assertEqual(benchmark['cases'], sum(len(r.get('arguments', [])) for r in rows))
        samples = benchmark['benchmark']['samples_ns']
        self.assertEqual(set(samples), {*report['abis'], 'zx', 'native'})
        for values in samples.values():
            self.assertEqual(len(values), 9)
            self.assertGreater(min(values), 0)
        self.assertEqual({key: median(values) for key, values in samples.items()},
                         benchmark['benchmark']['median_ns'])

    def test_ndk_stream_evidence_is_required_on_every_measured_cpu(self):
        report = site_ndk.read_report()
        for abi in report['abis']:
            with self.subTest(abi=abi):
                row = next(row for row in report['results']
                           if row['id'].startswith(abi + '/libc.so:vsnprintf@@'))
                self.assertEqual(row['status'], 'pass')
                self.assertEqual(row['reference'], [1] * len(row['arguments']))
                row['reference'][-1] = 0
                with self.assertRaisesRegex(ValueError, 'Invalid NDK postcondition'):
                    site_ndk.validate(report)
                row['reference'][-1] = 1

    def test_ndk_process_and_classification_checks(self):
        report = site_ndk.read_report()
        rows = {row['id']: row for row in report['results']}
        for abi in report['abis']:
            for name in ('isfinite', 'isinf', 'isnan', 'isnormal', 'free', 'rand', 'srand',
                         'setjmp', 'longjmp', 'stdin', 'stdout', 'stderr', 'tmpnam'):
                with self.subTest(abi=abi, name=name):
                    row = rows[f'{abi}/libc.so:{name}@@LIBC']
                    self.assertEqual(row['status'], 'pass')
                    self.assertEqual(row['reference'], [1])
                    for backend in ('zx', 'native'):
                        self.assertEqual(row['executors'][backend]['values'], [1])

    def test_ndk_lock_survives_the_acquiring_process(self):
        with tempfile.NamedTemporaryFile() as file:
            with open(file.name, 'a') as first, open(file.name, 'a') as second:
                site_ndk.targets.lock_device(first, timeout=0)
                with self.assertRaises(subprocess.CalledProcessError):
                    site_ndk.targets.lock_device(second, timeout=0)
            site_ndk.targets.lock_device(file, timeout=0)

    def test_ndk_rejects_incorrect_standard_output(self):
        behavior = site_ndk.behavior
        with self.assertRaisesRegex(ValueError, 'standard output prefix'):
            behavior.parse(behavior.process.PREFIX.replace('!ok', '!no'))
        with self.assertRaisesRegex(ValueError, 'Incomplete NDK behavior output'):
            behavior.parse(behavior.process.PREFIX)

    def test_inconsistent_inventory_cannot_write_a_page(self):
        page = Mock()
        with self.assertRaisesRegex(ValueError, 'pinned inventory'):
            compatibility.native_report('windows', 'Windows', 0, 'Win32 APIs',
                                        card=site.catalog_card, tag='', scorecard=site.scorecard,
                                        page=page)
        page.assert_not_called()


if __name__ == '__main__':
    unittest.main()
