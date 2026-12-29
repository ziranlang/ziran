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

    def test_system_libraries_require_the_matching_physical_reference(self):
        base = json.loads(site_ndk.REPORT.read_text())
        arm = site_ndk.targets.ARM
        with self.assertRaisesRegex(ValueError, 'set of measured NDK targets'):
            site_ndk.validate(dict(base, abis=[arm]))
        for probe, library in [(site_ndk.ndk_qualifiers, 'libandroid'),
                               (site_ndk.ndk_configmatch, 'libandroid'),
                               (site_ndk.ndk_obb, 'libandroid'),
                               (site_ndk.ndk_looper, 'libandroid'),
                               (site_ndk.ndk_sharedmem, 'libandroid'),
                               (site_ndk.ndk_engine, 'libOpenSLES'),
                               (site_ndk.ndk_datasource, 'libmediandk'),
                               (site_ndk.ndk_extractor, 'libmediandk'),
                               (site_ndk.ndk_g711, 'libmediandk'),
                               (site_ndk.ndk_mediaformat, 'libmediandk')]:
            for abis in ([], [site_ndk.targets.X86], list(site_ndk.targets.HOST),
                         [*site_ndk.targets.HOST, arm], [arm, arm], ['aarch64-linux-android']):
                with self.subTest(probe=probe, abis=abis), self.assertRaisesRegex(ValueError, 'physical ARMv7'):
                    site_ndk.validate(dict(base, abis=abis), probe=probe)
            with self.assertRaisesRegex(ValueError, 'system ' + library):
                site_ndk.validate(dict(base, abis=[arm], device=dict(base['device'], api=28)), probe=probe)

    def test_system_inputs_include_the_internal_implementations(self):
        self.assertEqual(site_ndk.SYSTEM_INPUTS.keys(), site_ndk.SYSTEM_REFERENCES.keys())
        for probe, required in [
                (site_ndk.ndk_configmatch, {'android/configuration.h', 'android/__configuration_match.h'}),
                (site_ndk.ndk_datasource, {'media/NdkMediaExtractor.h', 'media/NdkMediaDataSource.h',
                                           'pthread.h', '__pthread_locks.h'}),
                (site_ndk.ndk_extractor, {'media/NdkMediaExtractor.h', 'media/NdkMediaDataSource.h',
                                          'media/NdkMediaFormat.h', '__fd_io.h'}),
                (site_ndk.ndk_g711, {'media/NdkMediaCodec.h', 'media/__g711.h', 'media/NdkMediaFormat.h',
                                     '__clock_wait.h', 'modules/time/clock-host.c'}),
                (site_ndk.ndk_obb, {'android/obb.h', '__fd_io.h', '__file_types.h'}),
                (site_ndk.ndk_sharedmem, {'android/sharedmem.h', '__page_control.h', '__page_state.h'}),
                (site_ndk.ndk_looper, {'android/looper.h', 'sys/epoll.h', 'sys/eventfd.h'})]:
            with self.subTest(program=probe.__name__):
                self.assertTrue(required | {'android_system.py'} <= set(site_ndk.SYSTEM_INPUTS[probe]))

    def test_moto_reports_require_the_original_observations(self):
        arm = site_ndk.targets.ARM
        for name in ('rawcpu', 'threadexit'):
            path = site_ndk.CAPTURES[name][0]
            evidence = json.loads(path.read_text())
            timing = json.loads((site_ndk.ROOT / 'tests/benchmarks/coverage' / path.name).read_text())
            site_ndk.check_receipt(name, evidence, timing)
            with self.assertRaisesRegex(ValueError, 'Unmatched Moto'):
                changed = dict(evidence['artifacts'], moto_capture='0' * 64)
                site_ndk.check_receipt(name, dict(evidence, artifacts=changed), timing)
            with self.assertRaisesRegex(ValueError, 'ARM capture'):
                changed = dict(evidence['inputs'], **{'ndk_targets.py': '0' * 64})
                site_ndk.check_receipt(name, dict(evidence, inputs=changed), timing)
            row = next(row for row in evidence['results'] if row['id'].startswith(arm + '/'))
            row['reference'][0] = 0
            with self.assertRaisesRegex(ValueError, 'Inconsistent Moto output'):
                site_ndk.check_receipt(name, evidence, timing)
            timing['benchmark']['samples_ns'][arm][0] += 1
            with self.assertRaisesRegex(ValueError, 'Inconsistent Moto measurements'):
                site_ndk.check_receipt(name, evidence, timing)
        for name in site_ndk.REQUIRED_RECEIPTS | site_ndk.HISTORICAL_RECEIPTS.keys():
            without_receipt = dict(evidence, artifacts={})
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'Moto receipt'):
                site_ndk.check_receipt(name, without_receipt, {})
        for name in site_ndk.HISTORICAL_RECEIPTS:
            evidence = json.loads(site_ndk.CAPTURES[name][0].read_text())
            evidence['artifacts']['moto_capture'] = '0' * 64
            with self.assertRaisesRegex(ValueError, 'Moto receipt'):
                site_ndk.check_receipt(name, evidence, {})

    def test_ndk_timings_match_the_reported_program_and_cases(self):
        self.check_capture(json.loads(site_ndk.REPORT.read_text()), 'android-ndk')
        for key, (asset, _, _) in site_ndk.CAPTURES.items():
            with self.subTest(capture=key):
                self.check_capture(json.loads(asset.read_text()), 'android-ndk-' + key)

    def check_capture(self, report, name):
        path = site_ndk.ROOT / 'tests/benchmarks/coverage' / (name + '.json')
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

    def test_ndk_benchmarks_reject_stale_or_incomplete_timings(self):
        evidence = json.loads(site_ndk.REPORT.read_text())
        path = site_ndk.ROOT / 'tests/benchmarks/coverage/android-ndk.json'
        saved = json.loads(path.read_text())
        timing = saved['benchmark']
        samples = timing['samples_ns']
        for change in (dict(cases=saved['cases'] - 1), dict(inputs={}), dict(artifacts={}),
                       dict(benchmark=dict(timing, median_ns={})),
                       dict(benchmark=dict(timing, samples_ns={'zx': samples['zx']})),
                       *(dict(benchmark=dict(timing, samples_ns=dict(samples, zx=values)))
                         for values in (samples['zx'][:-1], [0] * 9, [True] * 9))):
            with self.assertRaises(ValueError):
                site_ndk.check_benchmark(evidence, dict(saved, **change))

    def test_ndk_rejects_changed_executor_zero_sign(self):
        report = json.loads(site_ndk.REPORT.read_text())
        abi = site_ndk.targets.X64
        row = next(row for row in report['results'] if row['id'].startswith(abi + '/')
                   and row['status'] == 'pass' and 0 in row['executors']['zx']['values'])
        values = row['executors']['zx']['values']
        position = values.index(0)
        values[position] = -values[position]
        with self.assertRaises(ValueError):
            site_ndk.validate(report)

    def test_ndk_rejects_boolean_results_in_place_of_measurements(self):
        base = json.loads(site_ndk.REPORT.read_text())
        path, probe, _ = site_ndk.CAPTURES['objects']
        capture = json.loads(path.read_text())
        row = capture['results'][0]
        for values in (row['reference'], row['executors']['zx']['values'], row['executors']['native']['values']):
            self.assertEqual(values[0], 1)
            values[0] = True
            with self.assertRaises(ValueError):
                site_ndk.merge_capture(base['results'], capture, probe)
            values[0] = 1
        row = next(r for r in base['results'] if r['status'] == 'pass' and 1 in r['reference'])
        row['reference'][row['reference'].index(1)] = True
        with self.assertRaises(ValueError):
            site_ndk.validate(base)

    def test_ndk_timings_require_the_recorded_method_and_host(self):
        for name, asset in [('android-ndk', site_ndk.REPORT), ('android-ndk-traps', site_ndk.CAPTURES['traps'][0])]:
            evidence = json.loads(asset.read_text())
            path = site_ndk.ROOT / 'tests/benchmarks/coverage' / (name + '.json')
            saved = json.loads(path.read_text())
            for change in (dict(host=''), dict(metric='CPU time'), dict(cases=float(saved['cases']))):
                with self.subTest(name=name, change=change), self.assertRaises(ValueError):
                    site_ndk.check_benchmark(evidence, dict(saved, **change))

    def test_ndk_base_requires_build_and_execution_inputs(self):
        report = json.loads(site_ndk.REPORT.read_text())
        for name in ('ziran-compile', 'ziran-run', 'native.py', 'ndk_targets.py', 'ndk_behavior.py',
                     'ndk_process.py', 'ndk_stdio.py', 'ndk_conversions.py', 'math.h', 'stdio.h'):
            inputs = report['inputs'].copy()
            del inputs[name]
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'fingerprint'):
                site_ndk.validate(dict(report, inputs=inputs))

    def test_ndk_requires_consistent_physical_device_metadata(self):
        base = json.loads(site_ndk.REPORT.read_text())
        device = base['device']
        for api in (None, False, '28', 0, -1):
            with self.subTest(api=api), self.assertRaisesRegex(ValueError, 'physical ARM'):
                site_ndk.validate(dict(base, device=dict(device, api=api)))
        captures = {key: json.loads(path.read_text()) for key, (path, _, _) in site_ndk.CAPTURES.items()}
        captures['extensions']['device'] = dict(device, api=device['api'] + 1)
        with self.assertRaisesRegex(ValueError, 'physical ARM'):
            site_ndk.combine(base, captures)

    def test_lp32_probes_require_both_32_bit_references(self):
        base = json.loads(site_ndk.REPORT.read_text())
        targets = site_ndk.targets
        exports = {row['id'].split('@@')[0] for row in base['results']}
        for probe, count, cases in ((site_ndk.ndk_time64, 11, 225), (site_ndk.ndk_pathparts, 2, 151),
                                    (site_ndk.ndk_pagealloc, 2, 20), (site_ndk.ndk_rawcalls, 7, 40),
                                    (site_ndk.ndk_rawsignals, 4, 44), (site_ndk.ndk_rawsockets, 2, 34),
                                    (site_ndk.ndk_rawconnect, 1, 15), (site_ndk.ndk_rawcreate, 1, 19),
                                    (site_ndk.ndk_rawwaits, 3, 39), (site_ndk.ndk_rawfds, 2, 45),
                                    (site_ndk.ndk_rawaffinity, 1, 14), (site_ndk.ndk_rawtimers, 5, 49),
                                    (site_ndk.ndk_rawcpu, 1, 8), (site_ndk.ndk_lp32locks, 4, 22),
                                    (site_ndk.ndk_rawactions, 2, 39), (site_ndk.ndk_rawmapping, 1, 11)):
            for abis in (list(targets.HOST), [*targets.HOST, targets.ARM], [targets.X86], [targets.ARM]):
                with self.subTest(probe=probe, abis=abis), self.assertRaisesRegex(ValueError, 'two LP32'):
                    site_ndk.validate(dict(base, abis=abis), probe=probe)
            self.assertEqual(len(probe.groups()), count)
            self.assertEqual(sum(map(len, probe.groups().values())), cases)
            for abi in (targets.X86, targets.ARM):
                for name in probe.groups():
                    self.assertIn(f'{abi}/libc.so:{name}', exports)
            with self.assertRaisesRegex(ValueError, 'Invalid LP32'):
                site_ndk.validate(dict(base, abis=[targets.X86, targets.ARM]), probe=probe)

    def test_raw_file_advice_requires_i686_alone(self):
        prior = json.loads(site_ndk.REPORT.read_text())['results']
        asset, probe, _ = site_ndk.CAPTURES['rawadvice']
        report = json.loads(asset.read_text())
        targets = site_ndk.targets
        self.assertEqual(len(probe.groups()['__fadvise64']), 20)
        self.assertEqual([row['id'] for row in report['results']], ['i686-linux-android/libc.so:__fadvise64@@LIBC'])
        for abis in ([], [targets.X64], [targets.ARM], list(targets.HOST), [targets.X86, targets.ARM]):
            with self.subTest(abis=abis), self.assertRaisesRegex(ValueError, 'only the i686'):
                site_ndk.merge_capture(prior, dict(report, abis=abis), probe)
        for key in ('moto_capture', targets.ARM, targets.X64, 'aarch64-linux-android'):
            for section in ('artifacts', 'inputs'):
                changed = dict(report[section], **{key: '0' * 64})
                with self.subTest(key=key, section=section), self.assertRaisesRegex(ValueError, 'only the i686'):
                    site_ndk.merge_capture(prior, dict(report, **{section: changed}), probe)
        with self.assertRaisesRegex(ValueError, 'exclusively on i686'):
            probe.check_inventory(dict(symbols=[report['results'][0]['id'], targets.ARM + '/libc.so:__fadvise64@@LIBC']))

    def test_arm_helpers_require_physical_arm_evidence_only(self):
        base = json.loads(site_ndk.REPORT.read_text())
        for probe, version in [(site_ndk.ndk_aeabi, 'LIBC_N'), (site_ndk.ndk_armatomics, 'LIBC')]:
            with self.subTest(probe=probe.__name__):
                self.check_arm_helpers(base, probe, version)

    def check_arm_helpers(self, base, probe, version):
        targets = site_ndk.targets
        names = set(probe.groups())
        entries = {row['id'] for row in base['results'] if row['id'].split(':')[1].split('@')[0] in names}
        self.assertEqual(entries, {f'{targets.ARM}/libc.so:{name}@@{version}' for name in names})
        for abis in (list(targets.HOST), [*targets.HOST, targets.ARM], [targets.X86, targets.ARM]):
            with self.subTest(abis=abis), self.assertRaisesRegex(ValueError, 'only the ARMv7'):
                site_ndk.validate(dict(base, abis=abis), probe=probe)
        with self.assertRaisesRegex(ValueError, 'physical ARM helper reference'):
            site_ndk.validate(dict(base, abis=[targets.ARM]), probe=probe)

    def test_arm_atomic_checks_cover_all_four_legacy_operations(self):
        probe = site_ndk.ndk_armatomics
        self.assertEqual({name: len(group) for name, group in probe.groups().items()},
                         {'__atomic_inc': 6, '__atomic_dec': 6, '__atomic_swap': 6, '__atomic_cmpxchg': 12})
        self.assertIn('armatomics', site_ndk.REQUIRED_RECEIPTS)
        self.assertEqual(site_ndk.PAIRED_DRIVERS['armatomics'], 'android_lp32.py --suite armatomics')
        with self.assertRaises(ValueError):
            probe.parse('__atomic_inc 1 1 1 1 1 1')

    def test_ndk_timing_metadata_preserves_integer_counts(self):
        evidence = json.loads(site_ndk.REPORT.read_text())
        path = site_ndk.ROOT / 'tests/benchmarks/coverage/android-ndk.json'
        saved = json.loads(path.read_text())
        timing = saved['benchmark']
        medians = timing['median_ns'].copy()
        medians['zx'] = float(medians['zx'])
        with self.assertRaisesRegex(ValueError, 'totals'):
            site_ndk.validate(dict(evidence, failed=False))
        for change in (dict(failed=False), dict(device=dict(saved['device'], api=28.0)),
                       dict(benchmark=dict(timing, median_ns=medians))):
            with self.assertRaises(ValueError):
                site_ndk.check_benchmark(evidence, dict(saved, **change))

    def test_ndk_device_captures_require_receipts_and_program_inputs(self):
        prior = json.loads(site_ndk.REPORT.read_text())['results']
        for key, header in [('qualifiers', 'android/configuration.h'), ('mediaformat', 'media/NdkMediaFormat.h'),
                            ('engine', '__android_engine.h'), ('pathparts', 'libgen.h'), ('time64', 'time64.h'),
                            ('rawwaits', 'sys/select.h'), ('rawfds', 'sys/ioctl.h'), ('rawconnect', 'sys/un.h'),
                            ('rawaffinity', 'sched.h'), ('rawcpu', 'sched.h'), ('rawtimers', '__clock_timer.h'),
                            ('rawsignals', '__signal_mask.h'), ('rawcalls', 'sys/vfs.h'),
                            ('pagealloc', '__aligned.h'), ('aeabi', '__aeabi.h')]:
            asset, probe, _ = site_ndk.CAPTURES[key]
            report = json.loads(asset.read_text())
            with self.subTest(name=key, field='receipt'), self.assertRaises(ValueError):
                artifacts = dict(report['artifacts'], moto_capture='')
                site_ndk.merge_capture(prior, dict(report, artifacts=artifacts), probe)
            with self.subTest(name=key, field=header), self.assertRaisesRegex(ValueError, 'fingerprint'):
                inputs = dict(report['inputs'])
                del inputs[header]
                site_ndk.merge_capture(prior, dict(report, inputs=inputs), probe)

    def test_ndk_arm64_receipt_binds_device_inputs_samples_and_output(self):
        key = 'arm64-base'
        report = json.loads(site_ndk.CAPTURES[key][0].read_text())
        path = site_ndk.ROOT / 'tests/benchmarks/coverage/android-ndk-arm64-base.json'
        timing = json.loads(path.read_text())
        site_ndk.check_receipt(key, report, timing)
        for field, changes in [('device', {'model': 'Other'}), ('inputs', {'native.py': '0' * 64}),
                               ('artifacts', {'arm64_capture': '0' * 64})]:
            invalid = {**report, field: {**report[field], **changes}}
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, 'ARM64'):
                site_ndk.check_receipt(key, invalid, timing)
        samples = timing['benchmark']['samples_ns'][site_ndk.targets.ARM64]
        samples[0] += 1
        with self.assertRaisesRegex(ValueError, 'ARM64 measurements'):
            site_ndk.check_receipt(key, report, timing)
        samples[0] -= 1
        row = next(r for r in report['results'] if 0 in r['reference'])
        index = row['reference'].index(0)
        row['reference'][index] *= -1
        with self.assertRaisesRegex(ValueError, 'ARM64 output'):
            site_ndk.check_receipt(key, report, timing)

    def test_ndk_table_reports_whole_program_medians_by_executor(self):
        report = site_ndk.read_report()
        table = site_ndk.benchmark_table(report['timings'])
        self.assertEqual(table.count('<th scope="row">'), 1 + len(site_ndk.CAPTURES))
        references = {*site_ndk.targets.HOST, site_ndk.targets.ARM, site_ndk.targets.ARM64}
        self.assertEqual(table.count('Untested'), sum(len(references - medians.keys())
                                                      for _, medians in report['timings'].values()))
        for cases, medians in report['timings'].values():
            self.assertIn(f'<td>{cases:,}</td>', table)
            for ns in medians.values():
                self.assertIn(f'<td>{ns / 1_000_000:.3f}</td>', table)
        self.assertEqual(site_ndk.benchmark_table({}), '')

    def test_ndk_paired_commands_preserve_published_measurements(self):
        for name, driver in site_ndk.PAIRED_DRIVERS.items():
            capture, compare = site_ndk.paired_commands(name)
            self.assertIn(driver + ' --record-moto', capture)
            self.assertIn(driver + ' --use-moto', compare)
            self.assertEqual(capture.split()[-1], compare.split()[-1])
            self.assertNotIn('--report', compare)
            self.assertTrue((site_ndk.ROOT / 'tests/benchmarks/coverage' / driver.split()[0]).is_file())

    def test_ndk_kernel_partitions_keep_every_published_host_check(self):
        for original, common, specific in (site_ndk.SOCKETS_PROBES, site_ndk.PIPES_PROBES,
                                            site_ndk.NOTIFY_PROBES, site_ndk.SENDERS_PROBES):
            key = original.__name__.removeprefix('ndk_')
            with self.subTest(key=key):
                path = site_ndk.REPORT.with_name(f'android-ndk-{key}.json')
                original_rows = json.loads(path.read_text())['results']
                expected = {row['id']: row['arguments'] for row in original_rows}
                measured = {}
                for part in (common, specific):
                    groups = part.groups()
                    for abi in site_ndk.targets.HOST:
                        exports = site_ndk.targets.exported_names(abi, groups)
                        for row in original_rows:
                            entry = row['id']
                            cpu, symbol = entry.split('/', 1)
                            export = symbol.split(':', 1)[1].split('@@', 1)[0]
                            if cpu == abi and export in exports:
                                self.assertNotIn(entry, measured)
                                measured[entry] = list(groups[exports[export]])
                self.assertEqual(measured, expected)

    def test_ndk_partitions_preserve_every_host_measurement(self):
        for key, probe, parts in [('files', site_ndk.ndk_files, ('fileops', 'linkmeta')),
                                  ('storage', site_ndk.ndk_storage, ('storeops', 'storekernel')),
                                  ('sockets', site_ndk.ndk_sockets, ('socketops', 'listeners')),
                                  ('pipes', site_ndk.ndk_pipes, ('filelocks', 'splices')),
                                  ('notify', site_ndk.ndk_notify, ('watchqueues', 'watchadd')),
                                  ('senders', site_ndk.ndk_senders, ('sigdelivery', 'processkill')),
                                  ('readiness', site_ndk.ndk_readiness, ('waitops', 'pwait2'))]:
            with self.subTest(key=key):
                self.check_partitions(key, probe, parts)

    def check_partitions(self, group, original_probe, parts):
        base = json.loads(site_ndk.REPORT.read_text())
        path = site_ndk.REPORT.with_name(f'android-ndk-{group}.json')
        original = json.loads(path.read_text())
        site_ndk.merge_capture(base['results'], original, original_probe)
        saved = site_ndk.ROOT / 'tests/benchmarks/coverage' / path.name
        site_ndk.check_benchmark(original, json.loads(saved.read_text()))
        self.assertEqual(original['abis'], list(site_ndk.targets.HOST))
        combined = base['results']
        for key in parts:
            path, probe, _ = site_ndk.CAPTURES[key]
            combined = site_ndk.merge_capture(combined, json.loads(path.read_text()), probe)
        additions = [row for old, row in zip(base['results'], combined)
                     if row != old and row['id'].split('/')[0] in site_ndk.targets.HOST]
        self.assertEqual(additions, original['results'])

    def test_ndk_segments_require_both_host_targets(self):
        prior = json.loads(site_ndk.REPORT.read_text())['results']
        path, probe, _ = site_ndk.CAPTURES['segments']
        report = json.loads(path.read_text())
        self.assertEqual(report['abis'], list(site_ndk.targets.HOST))
        self.assertEqual(len(report['results']), 6)
        for abis in ([site_ndk.targets.X64], [*site_ndk.targets.HOST, site_ndk.targets.ARM]):
            with self.assertRaisesRegex(ValueError, 'private x86'):
                site_ndk.merge_capture(prior, dict(report, abis=abis), probe)

    def test_ndk_ipc_controls_require_both_references_and_credit_only_valid_results(self):
        prior = json.loads(site_ndk.REPORT.read_text())['results']
        x86, x64 = site_ndk.targets.HOST
        for key, passed, total in [('semctl', 6, 36), ('msgctl', 4, 24), ('shmctl', 1, 11)]:
            path, probe, _ = site_ndk.CAPTURES[key]
            report = json.loads(path.read_text())
            self.assertEqual(report['abis'], [x64])
            self.assertEqual(len(report['results']), 1)
            self.assertTrue(report['results'][0]['id'].startswith(x64 + '/libc.so:' + key + '@@'))
            line = report['i686_ipc_diagnostic']
            values = probe.parse(line)[key]
            self.assertEqual((sum(values), len(values)), (passed, total))
            for change in (dict(abis=[x86, x64]), dict(i686_ipc_diagnostic=None),
                           dict(i686_ipc_diagnostic=line.replace(' 1', ' 0', 1)),
                           dict(inputs={**report['inputs'], x86: {}}),
                           dict(artifacts={**report['artifacts'], x86: ''})):
                with self.assertRaisesRegex(ValueError, 'i686'):
                    site_ndk.merge_capture(prior, dict(report, **change), probe)

    def test_ndk_special_inputs_and_trap_targets_are_required(self):
        prior = json.loads(site_ndk.REPORT.read_text())['results']
        for key in (
            'special', 'traps', 'objects', 'signals', 'console', 'quick', 'storeops',
            'storekernel', 'waitops', 'pwait2', 'sync', 'memstreams', 'filelocks', 'splices', 'timers',
            'finalizers', 'threadexit', 'environment', 'environ', 'memfd', 'socketops', 'listeners', 'accounts', 'numeric', 'services',
            'diagnostics', 'err', 'errx', 'verr', 'verrx', 'zones', 'calendar', 'back',
            'filenames', 'priorities', 'randomdraws', 'randomflags', 'questions', 'loc',
            'pathlimits', 'hostnames', 'deflate', 'inflate', 'codetables', 'trees', 'time64', 'pathparts', 'aeabi', 'cxxabi', 'volumes', 'nodes', 'metadata', 'watchqueues', 'watchadd',
            'sigdelivery', 'processkill', 'messages', 'msgctl', 'libstate', 'resstate', 'properties', 'limits', 'namedsem', 'hostfile',
            'logins', 'signal_stack', 'intervals', 'mappings', 'pages', 'semops', 'semctl', 'segments', 'shmctl', 'system', 'interfaces', 'ttypairs', 'ttycontrols',
            'alignment', 'usable', 'pagealloc', 'rawcalls', 'rawsignals', 'rawwaits', 'rawfds', 'rawconnect',
            'rawaffinity', 'rawcpu', 'rawadvice', 'rawtimers', 'prctl', 'schedset', 'machine', 'printq', 'assertions', 'logmask', 'ifrelease', 'ioctl',
            'rrtext', 'regex', 'fileops', 'linkmeta', 'zlib', 'gzip',
        ):
            path, probe, _ = site_ndk.CAPTURES[key]
            report = json.loads(path.read_text())
            headers = ['modules/math/ziran_bessel.h', 'modules/bytes/ziran_bytes.h']
            if key == 'objects':
                headers.extend(['modules/text/ziran_text.h', 'iconv.h', 'nl_types.h', 'spawn.h', 'fcntl.h',
                                'stdlib.h', '__random.h', 'errno.h'])
            if key == 'console':
                headers.extend(['wchar.h', '__wide_io.h', '__format.h', 'locale.h', 'stdarg.h', 'errno.h', '__filesystem.h'])
            if key == 'quick':
                headers.extend(['compiled_main.c', 'unistd.h', '__descriptors.h', '__fd_io.h'])
            if key == 'pathlimits':
                headers.extend(['compiled_main.c', 'unistd.h', 'fcntl.h', 'stdio.h', '__pathconf.h', '__paths.h',
                                '__fd_space.h', '__fd_channels.h', '__filesystem.h', 'errno.h'])
            if key == 'hostnames':
                headers.extend(['compiled_main.c', 'netdb.h', '__hostent.h', 'sys/socket.h', 'arpa/inet.h',
                                '__net_hex.h', 'errno.h'])
            if key in ('randomdraws', 'randomflags'):
                headers.extend(['compiled_main.c', 'sys/random.h', '__entropy.h', '__random.h', 'resolv.h', 'errno.h', *probe.MODULE_INPUTS])
            if key == 'loc':
                headers.extend(['arpa/nameser.h', 'resolv.h', '__resolver_loc.h'])
            if key == 'questions':
                headers.extend(['compiled_main.c', 'arpa/nameser.h', 'resolv.h', '__resolver_questions.h', '__entropy.h', 'errno.h', *probe.MODULE_INPUTS])
            if key == 'filenames':
                headers.extend(['compiled_main.c', 'sys/ipc.h', 'sys/stat.h', 'stdio.h', 'stdlib.h',
                                '__temp.h', '__environment.h', '__filesystem.h', '__paths.h', 'errno.h'])
            if key == 'priorities':
                headers.extend(['sched.h', 'errno.h'])
            if key == 'services':
                headers.extend(['compiled_main.c', 'netdb.h', 'sys/socket.h', 'netinet/in.h', 'arpa/inet.h',
                                '__numeric_address.h', '__services.h', '__service_table.h', 'errno.h'])
            if key in ('diagnostics', 'err', 'errx', 'verr', 'verrx'):
                headers.extend(['compiled_main.c', 'err.h', 'errno.h', 'stdarg.h', '__environment.h',
                                '__format.h', '__filesystem.h', '__descriptors.h', '__fd_io.h'])
            if key == 'diagnostics':
                headers.extend(['error.h', 'signal.h', 'netdb.h'])
            if key == 'aeabi':
                headers.extend(['android_lp32.py', 'compiled_main.c', '__aeabi.h', 'stddef.h', 'string.h'])
            if key in ('time64', 'pathparts'):
                headers.extend(['android_lp32.py', 'compiled_main.c', 'time64.h' if key == 'time64' else 'libgen.h'])
            if key in ('zones', 'calendar', 'time64'):
                headers.extend(['compiled_main.c', 'time.h', '__timezone.h', '__tzif.h', '__environment.h',
                                '__timespec.h', 'errno.h', *probe.MODULE_INPUTS])
            if key == 'calendar':
                headers.extend(['__strptime.h', 'strings.h', 'ctype.h', 'locale.h', '__locale.h'])
            if key == 'system':
                headers.extend(('compiled_main.c', 'stdlib.h', 'signal.h', '__signal_core.h', 'stdio.h', 'errno.h'))
            if key in ('segments', 'shmctl'):
                headers.extend(('compiled_main.c', 'sys/ipc.h', 'sys/shm.h', '__identity.h', '__filesystem.h',
                                '__sysconf.h', '__aligned.h', '__signal_core.h', '__signal_mask.h', '__signal_queue.h',
                                'sched.h', 'unistd.h', 'errno.h', *probe.MODULE_INPUTS))
            if key in ('semops', 'semctl'):
                headers.extend(('compiled_main.c', 'sys/ipc.h', 'sys/sem.h', '__identity.h', '__filesystem.h',
                                'sched.h', 'time.h', '__clock_wait.h', 'errno.h', *probe.MODULE_INPUTS))
            if key == 'pages':
                headers.extend(('__page_state.h', '__page_control.h', '__fd_io.h', '__signal_core.h',
                                '__signal_mask.h', 'signal.h', 'setjmp.h', 'string.h'))
            if key in ('mappings', 'pages'):
                headers.extend(('compiled_main.c', 'sys/mman.h', '__mapping.h', '__map_advice.h', '__aligned.h',
                                '__sysconf.h', '__filesystem.h', '__descriptors.h', 'fcntl.h', 'unistd.h',
                                'errno.h', *probe.MODULE_INPUTS))
            if key == 'signal_stack':
                headers.extend(('__signal_stack.h', '__signal_core.h', 'setjmp.h', '__clock_wait.h'))
            if key in ('intervals', 'signal_stack'):
                headers.extend(('compiled_main.c', 'sys/time.h', '__intervals.h', '__resources.h', '__signal_mask.h',
                                '__signal_queue.h', '__signal_wait.h', '__clock_read.h', 'signal.h',
                                'unistd.h', 'errno.h', *probe.MODULE_INPUTS))
            if key == 'logins':
                headers.extend(('compiled_main.c', 'unistd.h', '__login.h', 'pwd.h', '__accounts.h', '__identity.h',
                                'utmp.h', 'sys/time.h', 'errno.h', *probe.MODULE_INPUTS))
            if key == 'hostfile':
                headers.extend(('compiled_main.c', 'netdb.h', '__hostent.h', '__hostfile.h', '__host_reverse.h',
                                'arpa/inet.h', 'stdio.h', 'errno.h', '__filesystem.h', '__paths.h'))
            if key == 'namedsem':
                headers.extend(('compiled_main.c', 'semaphore.h', '__sync_deadline.h', 'limits.h', 'fcntl.h', 'errno.h'))
            if key == 'limits':
                headers.extend(('compiled_main.c', 'sys/resource.h', '__resources.h', '__prlimit.h', '__fd_limits.h',
                                '__identity.h', '__sysconf.h', 'unistd.h', '__descriptors.h', 'fcntl.h', 'errno.h',
                                *probe.MODULE_INPUTS))
            if key == 'properties':
                headers.extend(('compiled_main.c', 'sys/system_properties.h', 'android/api-level.h', 'string.h', 'time.h', '__clock_read.h',
                                '__clock_wait.h', 'stdint.h', 'stdlib.h', *probe.MODULE_INPUTS))
            if key == 'resstate':
                headers.extend(('compiled_main.c', 'resolv.h', '__resolver_questions.h', '__resolver_state.h',
                                '__entropy.h', 'arpa/nameser.h', 'arpa/inet.h', 'netinet/in.h', '__environment.h',
                                'errno.h', *probe.MODULE_INPUTS))
            if key == 'libstate':
                headers.extend(('compiled_main.c', 'ctype.h', 'stdio.h', 'stdio_ext.h', '__stream_descriptors.h',
                                'threads.h', 'pthread.h', 'sched.h', '__identity.h', 'errno.h', *probe.MODULE_INPUTS))
            if key in ('messages', 'msgctl'):
                headers.extend(('compiled_main.c', 'sys/ipc.h', 'sys/msg.h', '__identity.h', '__filesystem.h',
                                'sched.h', 'limits.h', 'unistd.h', 'errno.h', *probe.MODULE_INPUTS))
            if key in ('sigdelivery', 'processkill'):
                headers.extend(('compiled_main.c', 'signal.h', '__signal_core.h', '__signal_mask.h', '__signal_wait.h',
                                '__sigval.h', '__signal_queue.h', '__signal_calls.h', '__fd_channels.h',
                                '__descriptors.h', '__identity.h', 'sys/signalfd.h', 'pthread.h', 'errno.h',
                                'unistd.h', *probe.MODULE_INPUTS))
            if key in ('watchqueues', 'watchadd'):
                headers.extend(['sys/inotify.h', '__notify_events.h', '__notify_queue.h', '__fd_io.h', 'stdio.h', 'poll.h'])
            if key in ('nodes', 'metadata', 'watchqueues', 'watchadd'):
                headers.extend(['compiled_main.c', '__descriptors.h', '__fd_channels.h', '__filesystem.h',
                                '__paths.h', '__file_types.h', 'sys/stat.h', 'fcntl.h', 'unistd.h', 'errno.h'])
            if key == 'cxxabi':
                headers.extend(['compiled_main.c', 'cxxabi.h', 'stdio.h', '__aligned.h', 'stdlib.h', 'stdint.h', 'errno.h'])
            if key == 'volumes':
                headers.extend(['compiled_main.c', 'sys/statfs.h', 'sys/statvfs.h', 'sys/vfs.h', 'sys/stat.h',
                                '__sysconf.h', 'sys/sysinfo.h', '__descriptors.h', '__filesystem.h', '__paths.h',
                                'fcntl.h', 'unistd.h', 'errno.h', *probe.MODULE_INPUTS])
            if key == 'nodes':
                headers.extend(['__fifo.h', '__pipe_spans.h', '__fd_io.h', 'dirent.h', 'poll.h', 'stdio.h'])
            if key == 'metadata':
                headers.extend(['__file_owner.h', '__identity.h', '__statx.h', '__utimens.h', *probe.MODULE_INPUTS])
            if key == 'assertions':
                headers.extend(['compiled_main.c', 'assert.h', '__environment.h', 'stdlib.h', 'stdio.h'])
            if key == 'logmask':
                headers.extend(['compiled_main.c', 'syslog.h', 'errno.h'])
            if key in ('interfaces', 'ifrelease'):
                headers.extend(['compiled_main.c', '__host_info.h', 'net/if.h', 'ifaddrs.h', 'netdb.h',
                                'arpa/inet.h', 'netinet/in.h', 'sys/socket.h', 'errno.h', *probe.MODULE_INPUTS])
            if key in ('ttypairs', 'ttycontrols', 'ioctl'):
                headers.extend(['compiled_main.c', '__host_info.h', 'pty.h', 'sys/ioctl.h', 'termios.h',
                                '__terminal.h', '__descriptors.h', '__pathconf.h', '__fd_io.h', '__fd_space.h',
                                'unistd.h', 'fcntl.h', 'stdlib.h', 'errno.h', *probe.MODULE_INPUTS])
            if key == 'usable':
                headers.extend(['stdlib.h', 'string.h', '__string_ext.h', *probe.MODULE_INPUTS])
            if key == 'rawadvice':
                headers.extend(['android_lp32.py', 'compiled_main.c', '__fd_space.h', '__descriptors.h',
                                '__fd_io.h', '__filesystem.h', '__paths.h', 'fcntl.h', 'sys/stat.h', 'unistd.h', 'errno.h'])
            if key in ('rawaffinity', 'rawcpu'):
                headers.extend(['android_lp32.py', 'compiled_main.c', 'sched.h', 'unistd.h', '__identity.h',
                                'errno.h', '__host_info.h', 'string.h', *probe.MODULE_INPUTS])
            if key == 'rawtimers':
                headers.extend(['android_lp32.py', 'compiled_main.c', 'time.h', 'signal.h', 'errno.h', '__sigval.h',
                                '__clockid.h', '__clock_timer.h', '__timespec.h', '__host_info.h', *probe.MODULE_INPUTS])
            if key == 'rawconnect':
                headers.extend(['android_lp32.py', 'compiled_main.c', 'unistd.h', 'errno.h', 'sys/socket.h', 'sys/un.h',
                                'fcntl.h', '__descriptors.h', '__fd_channels.h', '__fd_io.h', '__fd_socket.h',
                                '__socket_names.h', '__socket_messages.h'])
            if key == 'rawfds':
                headers.extend(['android_lp32.py', 'compiled_main.c', 'unistd.h', 'errno.h', 'sys/socket.h', 'sys/ioctl.h',
                                'fcntl.h', '__descriptors.h', '__fd_channels.h', '__fd_io.h', '__fd_socket.h',
                                '__terminal.h', '__socket_messages.h'])
            if key == 'rawwaits':
                headers.extend(['android_lp32.py', 'compiled_main.c', 'unistd.h', 'errno.h', 'signal.h', '__signal_mask.h',
                                '__signal_wait.h', '__sigset.h', 'poll.h', 'sys/epoll.h', 'sys/select.h', '__fd_timer.h',
                                '__fd_channels.h', '__descriptors.h', 'time.h', '__clock_wait.h', '__clock_read.h',
                                '__timespec.h', *probe.MODULE_INPUTS])
            if key == 'rawsignals':
                headers.extend(['android_lp32.py', 'compiled_main.c', 'unistd.h', '__identity.h', 'errno.h', 'signal.h',
                                '__signal_mask.h', '__signal_wait.h', '__signal_calls.h', '__signal_queue.h', '__sigset.h',
                                '__signal_core.h', 'time.h', '__clock_wait.h', '__timespec.h', *probe.MODULE_INPUTS])
            if key == 'rawcalls':
                headers.extend(['android_lp32.py', 'compiled_main.c', 'unistd.h', '__identity.h', 'errno.h',
                                'sys/resource.h', '__resources.h', '__host_info.h', '__filesystem.h', '__paths.h',
                                'fcntl.h', '__descriptors.h', '__fd_io.h', 'sys/stat.h', 'sys/vfs.h', *probe.MODULE_INPUTS])
            if key == 'pagealloc':
                headers.extend(['android_lp32.py', 'unistd.h', '__host_info.h', '__sysconf.h', *probe.MODULE_INPUTS])
            if key in ('alignment', 'usable', 'pagealloc'):
                headers.extend(['compiled_main.c', '__aligned.h', 'malloc.h', 'stdint.h', 'errno.h'])
            if key == 'schedset':
                headers.extend(['compiled_main.c', '__host_info.h', 'sched.h', 'pthread.h', '__pthread_local.h',
                                '__identity.h', '__resources.h', 'sys/resource.h', 'unistd.h', 'errno.h',
                                'string.h', 'ziran_value.h', *probe.MODULE_INPUTS])
            if key == 'prctl':
                headers.extend(['compiled_main.c', '__host_info.h', 'sys/prctl.h', 'stdarg.h', 'errno.h',
                                'pthread.h', '__pthread_local.h', '__identity.h', *probe.MODULE_INPUTS])
            if key == 'machine':
                headers.extend(['compiled_main.c', '__host_info.h', 'sys/utsname.h', 'sys/sysinfo.h',
                                '__sysconf.h', '__resources.h', '__clock_type.h', '__clock_timer.h', 'sys/resource.h',
                                'sys/times.h', 'sys/time.h', 'sched.h', '__pthread_local.h', 'pthread.h',
                                '__identity.h', 'unistd.h', 'errno.h', 'limits.h', *probe.MODULE_INPUTS])
            if key == 'printq':
                headers.extend(['compiled_main.c', 'resolv.h', '__resolver_print.h', 'arpa/nameser.h',
                                '__resolver_records.h', '__resolver_rdata.h', 'arpa/inet.h', 'errno.h',
                                '__resolver_symbols.h', '__resolver_encoding.h', '__resolver_loc.h',
                                'time.h', '__tzif.h', 'modules/text/ziran_text.h', *probe.MODULE_INPUTS])
            if key == 'rrtext':
                headers.extend(['arpa/nameser.h', '__resolver_records.h', '__resolver_rdata.h', 'arpa/inet.h',
                                '__resolver_symbols.h', '__resolver_encoding.h', '__resolver_loc.h', 'errno.h',
                                'time.h', '__tzif.h', 'modules/text/ziran_text.h', *probe.MODULE_INPUTS])
            if key == 'regex':
                headers.extend(['regex.h', '__regex_pattern.h', 'wctype.h', 'ctype.h',
                                'modules/text/ziran_text.h', *probe.MODULE_INPUTS])
            if key == 'numeric':
                headers.extend(['compiled_main.c', 'netdb.h', 'sys/socket.h', 'netinet/in.h', 'arpa/inet.h',
                                '__numeric_address.h', '__net_hex.h', 'errno.h'])
            if key == 'accounts':
                headers.extend(['compiled_main.c', 'pwd.h', 'grp.h', '__accounts.h', '__identity.h', 'errno.h'])
            if key == 'memfd':
                headers.extend(['compiled_main.c', 'linux/memfd.h', 'sys/mman.h', 'sys/stat.h',
                                '__fd_space.h', '__fd_channels.h', '__splice.h', '__pipe_spans.h'])
            if key in ('socketops', 'listeners'):
                headers.extend(['compiled_main.c', 'sys/socket.h', 'sys/un.h', 'sys/uio.h', 'netinet/in.h',
                                '__iovec.h', '__fd_channels.h', '__fd_socket.h', '__socket_messages.h',
                                '__socket_names.h', 'poll.h', 'sys/epoll.h', 'signal.h'])
            if key in ('finalizers', 'threadexit'):
                headers.extend(['compiled_main.c', 'unistd.h', '__descriptors.h', '__fd_io.h', 'stdlib.h'])
            if key == 'environ':
                headers.extend(['__environ.h', 'ziran_value.h', 'string.h', *probe.MODULE_INPUTS])
            if key in ('environment', 'environ'):
                headers.extend(['compiled_main.c', '__environment.h', 'stdlib.h', 'unistd.h', 'errno.h'])
            if key in ('filelocks', 'splices'):
                headers.extend(['compiled_main.c', 'sys/file.h', 'sys/uio.h', 'signal.h', '__fd_channels.h',
                                '__iovec.h', '__pipe_spans.h', '__splice.h', '__file_locks.h', '__fd_transfer.h'])
            if key == 'timers':
                headers.extend(['compiled_main.c', 'sys/timerfd.h', '__fd_channels.h', '__fd_timer.h',
                                'poll.h', 'sys/epoll.h', 'sys/select.h', 'time.h', 'sys/time.h', '__clockid.h',
                                '__timespec.h', '__clock_read.h', '__clock_wait.h', *probe.MODULE_INPUTS])
            if key == 'memstreams':
                headers.extend(['compiled_main.c', '__memstream.h', '__memstream_open.h', '__stream_hooks.h',
                                '__stream_open.h', '__stream_descriptors.h', '__stream_ext.h', '__multibyte.h',
                                'wchar.h', '__wide_io.h', '__format.h', '__fd_channels.h'])
            if key == 'sync':
                headers.extend(['compiled_main.c', 'errno.h', 'limits.h', 'pthread.h', 'threads.h', 'semaphore.h',
                                '__pthread_locks.h', '__pthread_local.h', '__sync_deadline.h', '__identity.h',
                                '__clockid.h', '__timespec.h', '__clock_read.h', '__clock_wait.h', *probe.MODULE_INPUTS])
            if key in ('waitops', 'pwait2'):
                headers.extend(['compiled_main.c', 'signal.h', '__signal_mask.h', '__signal_wait.h', '__sigset.h',
                                '__identity.h', '__fd_channels.h', 'sys/eventfd.h', 'sys/signalfd.h', 'sys/uio.h',
                                'poll.h', 'sys/epoll.h', 'sys/select.h', 'time.h', 'sys/time.h', '__clockid.h',
                                '__timespec.h', '__clock_read.h', '__clock_wait.h', *probe.MODULE_INPUTS])
            if key in ('storeops', 'storekernel'):
                headers.extend(['compiled_main.c', 'sys/stat.h', '__fd_space.h', '__temp.h', '__fd_transfer.h',
                                'sys/sendfile.h', 'sys/uio.h', 'linux/close_range.h', 'linux/fs.h', 'android/fdsan.h', 'linux/xattr.h', 'sys/xattr.h'])
            if key == 'signals':
                headers.extend(['signal.h', '__sigset.h', '__signal_mask.h', 'setjmp.h', 'stdlib.h', 'errno.h'])
            if key in ('fileops', 'linkmeta', 'storeops', 'storekernel', 'waitops', 'pwait2', 'memstreams', 'filelocks', 'splices', 'timers', 'memfd', 'socketops', 'listeners', 'gzip'):
                headers.extend(['__filesystem.h', '__descriptors.h', '__fd_io.h'])
            if key in ('back', 'deflate', 'inflate', 'trees'):
                headers.extend(['__zstream.h', '__inflate_back.h', '__zdeflate.h', '__zinflate.h'])
            if key == 'trees':
                headers.append('__ztrees.h')
            if key in ('codetables', 'trees'):
                headers.extend(['__zlib_codes.h', 'compiled_main.c'])
            if key in ('zlib', 'gzip', 'back', 'deflate', 'inflate', 'codetables', 'trees'):
                headers.extend(['zlib.h', '__gzfile.h', *probe.MODULE_INPUTS])
                for abi in report['abis']:
                    inputs = report['inputs'].copy()
                    inputs[abi] = inputs[abi].copy()
                    del inputs[abi]['libz.a']
                    with self.assertRaisesRegex(ValueError, 'archives'):
                        site_ndk.merge_capture(prior, dict(report, inputs=inputs), probe)
            for header in headers:
                with self.subTest(probe=key, header=header):
                    inputs = report['inputs'].copy()
                    del inputs[header]
                    with self.assertRaisesRegex(ValueError, 'fingerprint'):
                        site_ndk.merge_capture(prior, dict(report, inputs=inputs), probe)
        path, probe, _ = site_ndk.CAPTURES['traps']
        report = json.loads(path.read_text())
        report['abis'].append(site_ndk.targets.ARM)
        with self.assertRaisesRegex(ValueError, 'require x86'):
            site_ndk.merge_capture(prior, report, probe)

    def test_ndk_stream_evidence_is_required_on_every_measured_cpu(self):
        report = json.loads(site_ndk.REPORT.read_text())
        for abi in report['abis']:
            with self.subTest(abi=abi):
                row = next(row for row in report['results']
                           if row['id'].startswith(abi + '/libc.so:vsnprintf@@'))
                self.assertEqual(row['status'], 'pass')
                self.assertEqual(row['reference'], [1] * len(row['arguments']))
                row['reference'][-1] = 0.0
                with self.assertRaisesRegex(ValueError, 'Invalid NDK postcondition'):
                    site_ndk.validate(report)
                row['reference'][-1] = 1.0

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

    def test_extensions_do_not_reassign_or_drop_any_original_measurements(self):
        base = json.loads(site_ndk.REPORT.read_text())
        captures = {key: json.loads(path.read_text()) for key, (path, _, _) in site_ndk.CAPTURES.items()}
        result = site_ndk.combine(base, captures)
        self.assertEqual(result['verified'], base['verified'] + sum(r['verified'] for r in captures.values()))
        expected = {row['id']: row for report in captures.values() for row in report['results']}
        for old, current in zip(base['results'], result['results'], strict=True):
            self.assertEqual(current, expected.get(old['id'], old))
        for key, report in captures.items():
            probe = site_ndk.CAPTURES[key][1]
            for abi in report['abis']:
                self.assertEqual(sum(row['id'].startswith(abi + '/') for row in report['results']),
                                 len(probe.groups()) if probe else len(list(site_ndk.behavior.cases())))
        del captures['io']
        with self.assertRaisesRegex(ValueError, 'Missing'):
            site_ndk.combine(base, captures)

    def test_sparse_capture_keeps_inventory_order_and_total(self):
        prior = json.loads(site_ndk.REPORT.read_text())['results']
        path, probe, _ = site_ndk.CAPTURES['objects']
        report = json.loads(path.read_text())
        additions = {row['id']: row for row in report['results']}
        report['results'].reverse()
        merged = site_ndk.merge_capture(prior, report, probe)
        self.assertEqual(merged, [additions.get(row['id'], row) for row in prior])
        self.assertTrue(all(row['status'] == 'untested' for row in prior if row['id'] in additions))
        for field in ('total', 'missing', 'untested'):
            with self.subTest(field=field), self.assertRaises(ValueError):
                site_ndk.merge_capture(prior, dict(report, **{field: len(additions)}), probe)
        with self.assertRaisesRegex(ValueError, 'inventory'):
            site_ndk.merge_capture(prior[::-1], report, probe)
        with self.assertRaisesRegex(ValueError, 'inventory'):
            site_ndk.merge_capture(prior[:-1] + prior[:1], report, probe)

    def test_extensions_reject_missing_or_relabelled_evidence(self):
        prior = json.loads(site_ndk.REPORT.read_text())['results']
        for path, probe, _ in site_ndk.CAPTURES.values():
            report = json.loads(path.read_text())
            rows = report['results']
            original = next(r for r in prior if r['status'] == 'pass')
            for invalid in [rows[:-1], rows + rows[:1], rows + [original],
                            [dict(rows[0], id='invented'), *rows[1:]],
                            [dict(rows[0], reference=[0] * len(rows[0]['reference'])), *rows[1:]]]:
                with self.assertRaises(ValueError):
                    site_ndk.merge_capture(prior, dict(report, results=invalid), probe)
            merged = site_ndk.merge_capture(prior, report, probe)
            with self.assertRaisesRegex(ValueError, 'Overlapping'):
                site_ndk.merge_capture(merged, report, probe)
            rows[0]['executors']['zx']['values'][0] = 0
            with self.assertRaises(ValueError):
                site_ndk.merge_capture(prior, report, probe)
            rows[0]['executors']['zx']['values'][0] = 1
            prior = merged

    def test_posix_measurements_require_the_complete_program(self):
        base = json.loads(site_ndk.REPORT.read_text())
        posix = json.loads(site_ndk.POSIX.read_text())
        for key in ('ndk_attributes.py', 'ndk_local.py', 'ndk_checked.py', 'ndk_libc_predicates.py'):
            inputs = posix['inputs'].copy()
            del inputs[key]
            with self.assertRaisesRegex(ValueError, 'fingerprint'):
                site_ndk.merge_capture(base['results'], dict(posix, inputs=inputs), site_ndk.posix)

    def test_ndk_resolver_export_names_are_abi_specific(self):
        targets = site_ndk.targets
        for abi in (targets.X86, targets.ARM):
            self.assertEqual(targets.exported_name(abi, 'ns_get16'), '__ns_get16')
            with self.assertRaisesRegex(ValueError, 'Ambiguous'):
                targets.exported_names(abi, ['ns_get16', '__ns_get16'])
        self.assertEqual(targets.exported_name(targets.X64, 'ns_get16'), 'ns_get16')
        for abi in (*targets.HOST, targets.ARM):
            for name in ('dn_expand', '__dn_comp', 'drand48'):
                self.assertEqual(targets.exported_name(abi, name), name)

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
