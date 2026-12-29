"""Check ordered, digest-protected Android probe and result downloads."""

from hashlib import sha256
import json
from pathlib import Path
from statistics import median
import tempfile
import unittest
from unittest.mock import patch

import coverage_shards
import site_android


class AndroidShards(unittest.TestCase):
    def test_enum_member_signatures(self):
        owner = 'android/database/CursorJoiner$Result'
        source = 'android.database.CursorJoiner.Result'
        methods = [f'values()[L{owner};', f'valueOf(Ljava/lang/String;)L{owner};']
        inventory = {f'{owner}#{member}' for member in methods}
        field = dict(id=f'{owner}#LEFT:L{owner};', name=f'{source}.LEFT', kind='field')
        site_android.check_enum(field, inventory)
        for method in methods:
            site_android.check_enum(dict(id=f'{owner}#{method}', name=f'{source}.{method}', kind='method'), inventory)
        with self.assertRaisesRegex(ValueError, 'enum owner'):
            site_android.check_enum(field, set())
        for invalid in (dict(field, id=f'{owner}#LEFT:Ljava/lang/Object;'), dict(field, kind='method'),
                        dict(field, name=f'{source}.RIGHT'), dict(field, id=f'{owner}#getName()V', kind='method')):
            with self.assertRaisesRegex(ValueError, 'enum member'):
                site_android.check_enum(invalid, inventory)

    def test_shared_enum_owners(self):
        for owner in ('javax/net/ssl/SSLEngineResult$Status', 'javax/net/ssl/SSLEngineResult$HandshakeStatus',
                      'java/time/Month', 'javax/unrelated/Status'):
            source = owner.replace('/', '.').replace('$', '.')
            methods = [f'values()[L{owner};', f'valueOf(Ljava/lang/String;)L{owner};']
            inventory = {f'{owner}#{member}' for member in methods}
            row = dict(id=f'{owner}#{methods[0]}', name=f'{source}.{methods[0]}', kind='method')
            with self.subTest(owner=owner):
                if owner.startswith('javax/net/ssl/'):
                    site_android.check_enum(row, inventory)
                else:
                    with self.assertRaisesRegex(ValueError, 'enum owner'):
                        site_android.check_enum(row, inventory)

    def test_patched_enum_evidence_is_required_per_batch(self):
        owner = 'java/time/Month'
        keys = [owner + '#values()[L' + owner + ';', owner + '#valueOf(Ljava/lang/String;)L' + owner + ';']
        probe = dict(enums=keys, module_enums=[owner])
        patched = site_android.module_enums(probe)
        row = dict(id=keys[0], kind='method', name=keys[0].replace('#', '.').replace('/', '.', 2))
        site_android.check_enum(row, set(keys), patched)
        for bad in (dict(enums=keys), dict(probe, module_enums=[owner, owner]),
                    dict(probe, module_enums=['java/time/DayOfWeek']),
                    dict(probe, enums=keys + ['android/example/Other#FIELD:I'])):
            with self.assertRaisesRegex(ValueError, 'module evidence'):
                site_android.module_enums(bad)

    def test_dispatch_and_bootstrap_types_need_evidence(self):
        probe = dict(types=['java/sql/Date'], module_types=['java.sql/java/sql/Date'])
        measurement = dict(enum_sdk='android-37.0', android_inputs={'java-types/java_types.py': 'a' * 64})
        self.assertTrue(site_android.check_modules(probe, measurement))
        for patch in ([], ['java.sql/java/sql/Time'], ['java.base/java/sql/Date'], ['unknown/java/sql/Date']):
            with self.assertRaisesRegex(ValueError, 'module evidence'):
                site_android.check_modules(dict(probe, module_types=patch), measurement)
        with self.assertRaisesRegex(ValueError, 'module evidence'):
            site_android.check_modules(probe, dict(measurement, enum_sdk='jdk-21'))
        with self.assertRaisesRegex(ValueError, 'callback contracts'):
            site_android.check_dispatch([dict(id='Callbacks0', callbacks=['android/example#foo()V'], sha256='a' * 64)])

    def test_time_unit_needs_its_own_enum_patch(self):
        owner = 'java/util/concurrent/TimeUnit'
        other = 'java/util/concurrent/Future$State'
        key = f'enum/java.base/{owner}.class'
        digest = site_android.TIME_UNIT_SHA256
        measurement = {'artifacts': {key: digest}}
        self.assertTrue(site_android.check_enum_patch([owner], measurement))
        self.assertFalse(site_android.check_enum_patch([other], measurement))
        for patches in ({}, {key: 'a' * 64}, {key.replace('enum/', 'isolated/'): digest}):
            with self.assertRaisesRegex(ValueError, 'TimeUnit enum patch'):
                site_android.check_enum_patch([owner], {'artifacts': patches})
        with self.assertRaisesRegex(ValueError, 'TimeUnit enum patch'):
            site_android.check_enum_patch([owner, other], measurement)

    def test_isolated_classes_must_match_the_pinned_jar_and_batch(self):
        names = ['java/util/zip/ZipEntry', 'java/util/zip/ZipFile']
        probe = dict(types=names)
        a, b = [f'isolated/java.base/{name}.class' for name in names]
        files = {a: 'a' * 64, b: 'b' * 64}
        digest = sha256(coverage_shards.encode([[names[0], files[a]], [names[1], files[b]]])).hexdigest()
        with patch.object(site_android, 'ISOLATED_SHA256', digest):
            site_android.check_isolated([probe], dict(files, compiler='c' * 64))
            for invalid in ({}, {a: files[a]}, {a: files[b], b: files[a]},
                            {**files, 'isolated/extra.class': 'd' * 64}):
                with self.assertRaisesRegex(ValueError, 'isolated Android class'):
                    site_android.check_isolated([probe], invalid)
            for probes in ([], [probe, probe], [dict(types=names[:1]), dict(types=names[1:])]):
                with self.assertRaisesRegex(ValueError, 'isolated Android'):
                    site_android.check_isolated(probes, files)

    def test_java_callbacks_need_distinct_module_and_generator_evidence(self):
        keys = ['java/io/Closeable#close()V', 'java/sql/Driver#getMajorVersion()I']
        modules = ['java.base/java/io/Closeable', 'java.sql/java/sql/Driver']
        inputs = dict.fromkeys(('callbacks/generate.py', 'java-types/java_types.py',
                                'java-types/bootstrap.py', 'java-types/functions.py'), 'b' * 64)
        measurement = dict(enum_sdk='android-37.0', android_inputs=inputs)
        probe = dict(id='JavaCallbacks0', callbacks=keys, module_callbacks=modules,
                     bootclasspath='c' * 64, sha256='a' * 64)
        self.assertTrue(site_android.check_java_callbacks(probe, measurement))
        self.assertFalse(site_android.check_functions(probe, measurement))
        for overrides in (dict(module_callbacks=modules[::-1]), dict(module_callbacks=[]),
                          dict(module_types=modules), dict(module_functions=modules),
                          dict(bootclasspath=None), dict(callbacks=keys + ['android/other#m()I'])):
            with self.assertRaisesRegex(ValueError, 'callback module'):
                site_android.check_java_callbacks(dict(probe, **overrides), measurement)
        for missing in inputs:
            with self.assertRaisesRegex(ValueError, 'callback module'):
                site_android.check_java_callbacks(probe, dict(measurement, android_inputs=dict(inputs, **{missing: ''})))
        with self.assertRaisesRegex(ValueError, 'callback contracts'):
            site_android.check_dispatch([probe])

    def test_functions_require_the_exact_patch_and_executed_source(self):
        owner = 'java/util/function/IntSupplier'
        keys = [owner + '#getAsInt()I']
        probe = dict(id='AndroidFunctions', callbacks=keys, sha256='a' * 64,
                     module_functions=['java.base/' + owner])
        inputs = {'java-types/functions.py': 'b' * 64, 'java-types/java_types.py': 'c' * 64}
        measurement = dict(enum_sdk='android-37.0', android_inputs=inputs)
        with self.assertRaisesRegex(ValueError, 'function interface'):
            site_android.check_functions(probe, measurement)
        digest = site_android.sha256(coverage_shards.encode([probe['id'], keys, probe['sha256']])).hexdigest()
        with patch.object(site_android, 'FUNCTION_SHA256', {len(keys): digest}):
            self.assertTrue(site_android.check_functions(probe, measurement))
            for change in (dict(module_functions=[]), dict(module_functions=['java.base/java/util/Map']),
                           dict(bootclasspath='unpatched'), dict(sha256='d' * 64), dict(callbacks=[])):
                with self.assertRaisesRegex(ValueError, 'function interface'):
                    site_android.check_functions(dict(probe, **change), measurement)
            for change in (dict(enum_sdk='jdk-21'), dict(android_inputs={})):
                with self.assertRaisesRegex(ValueError, 'function interface'):
                    site_android.check_functions(probe, dict(measurement, **change))

    def test_functions_patch_each_declaring_interface_once(self):
        keys = ['java/util/Comparator#compare(Ljava/lang/Object;Ljava/lang/Object;)I',
                'java/util/Comparator#equals(Ljava/lang/Object;)Z',
                'java/beans/PropertyChangeListener#propertyChange(Ljava/beans/PropertyChangeEvent;)V',
                'java/util/logging/Filter#isLoggable(Ljava/util/logging/LogRecord;)Z']
        modules = ['java.base/java/util/Comparator', 'java.desktop/java/beans/PropertyChangeListener',
                   'java.logging/java/util/logging/Filter']
        probe = dict(id='AndroidFunctions', callbacks=keys, sha256='a' * 64, module_functions=modules)
        measurement = dict(enum_sdk='android-37.0', android_inputs={
            'java-types/functions.py': 'b' * 64, 'java-types/java_types.py': 'c' * 64})
        digest = site_android.sha256(coverage_shards.encode([probe['id'], keys, probe['sha256']])).hexdigest()
        with patch.object(site_android, 'FUNCTION_SHA256', {len(keys): digest}):
            self.assertTrue(site_android.check_functions(probe, measurement))
            for wrong in (modules[1:], [modules[0], *modules], [*modules[:2], 'java.base/java/util/logging/Filter']):
                with self.assertRaisesRegex(ValueError, 'function interface'):
                    site_android.check_functions(dict(probe, module_functions=wrong), measurement)

    def test_recorded_callback_and_class_checks_require_their_inputs(self):
        report = site_android.read_report()
        inputs = report['measurement']['android_inputs']
        for path in ('callbacks/generate.py', 'callbacks/verify.ts', 'callbacks/dispatch_reference.py'):
            original = inputs.pop(path)
            with self.assertRaisesRegex(ValueError, 'callback verifier input'):
                site_android.check_evidence(report)
            inputs[path] = original
        artifacts = report['measurement']['artifacts']
        patches = [key for key in artifacts if key.startswith('isolated/')]
        self.assertEqual(len(patches), 23)
        artifacts[patches[0]] = '0' * 64
        with self.assertRaisesRegex(ValueError, 'isolated Android class'):
            site_android.check_evidence(report)

    def test_evidence_preserves_inventory_and_batch_boundaries(self):
        report = site_android.read_report()
        row = next(item for item in report['results'] if item['status'] == 'untested')
        original = row['id']
        row['id'] += 'Changed'
        with self.assertRaisesRegex(ValueError, 'pinned API entries'):
            site_android.check_evidence(report)
        row['id'] = original
        first, second = [probe for probe in report['probes'] if len(probe['fields']) > 1][:2]
        second['fields'].append(first['fields'].pop())
        with self.assertRaisesRegex(ValueError, 'reference output'):
            site_android.check_evidence(report)
        second['id'] = first['id']
        with self.assertRaisesRegex(ValueError, 'duplicate Android batch'):
            site_android.check_evidence(report)

    def test_protected_field_requires_a_pinned_package_reader(self):
        key = 'android/icu/util/Calendar#ONE_HOUR:I'
        packages = {key: 'android.icu.util'}
        digest = 'a' * 64
        probe = dict(fields=[key], bootclasspath=digest,
                     package_sources={'android.icu.util.Reader': 'b' * 64})
        site_android.check_readers(probe, packages, digest)
        for change in (dict(package_sources={}), dict(bootclasspath='wrong'),
                       dict(package_sources={'android.view.Reader': 'b' * 64}),
                       dict(package_sources={'android.icu.util.Reader': 'bad'})):
            with self.assertRaisesRegex(ValueError, 'package readers'):
                site_android.check_readers(dict(probe, **change), packages, digest)
        with self.assertRaisesRegex(ValueError, 'access package'):
            site_android.check_readers(probe, {key: 'android.view'}, digest)

    def test_full_benchmark_matches_each_measured_batch(self):
        report = site_android.read_report()
        benchmark = json.loads((site_android.ROOT / 'tests/benchmarks/coverage/android-full.json').read_text())
        for key in ('pin', 'reference', 'total', 'verified'):
            self.assertEqual(benchmark[key], report[key], key)
        measurement = report['measurement']
        self.assertTrue(measurement['imports_stable'])
        for key in ('android_inputs', 'enum_sdk', 'capture_sha256', 'artifacts'):
            self.assertEqual(benchmark[key], measurement[key], key)
        batches = []
        for probe in report['probes']:
            count = sum(len(probe.get(key, [])) for key in ('fields', 'types', 'enums', 'callbacks'))
            batch = dict(id=probe['id'], sha256=probe['sha256'], count=count)
            if 'package_sources' in probe:
                batch['package_sources'] = probe['package_sources']
            batches.append(batch)
        self.assertEqual(benchmark['batches'], batches)
        self.assertEqual(sum(b['count'] for b in batches), report['verified'])
        samples = benchmark['samples_ns']
        self.assertEqual(set(samples), {'reference', 'zx', 'portable', 'native'})
        for values in samples.values():
            self.assertEqual(len(values), 9)
            self.assertGreater(min(values), 0)
        self.assertEqual(benchmark['median_ns'], {key: median(v) for key, v in samples.items()})

        table = site_android.benchmark_table(report, benchmark)
        self.assertEqual(table.count('<th scope="row">'), 4)
        self.assertIn(f'{len(batches):,} batches', table)
        self.assertIn(f'{report["verified"]:,} passing entries', table)
        for name, label in site_android.EXECUTORS.items():
            self.assertIn(f'>{label}</th><td>{median(samples[name]) / 1_000_000:,.3f}</td>', table)

    def test_import_digest_binds_the_measured_modules_and_headers(self):
        measurement = site_android.read_report()['measurement']
        imports = [item for item in measurement['capture']['inputs']
                   if item['path'].startswith(('modules/', 'src/compiler/frontends/c99/include/'))
                   or item['path'] in ('src/compiler/frontends/java/calendar.c', 'src/compiler/frontends/java/numeric.c')]
        self.assertTrue(any(item['path'].startswith('modules/host/') for item in imports))
        self.assertTrue(any(item['path'].endswith('/include/stdlib.h') for item in imports))
        digest = sha256(coverage_shards.encode(imports)).hexdigest()
        self.assertEqual(measurement['frozen_imports_sha256'], digest)
        site_android.check_imports(measurement)
        for changed in (imports[:-1], imports[::-1], [dict(imports[0], sha256='0' * 64), *imports[1:]]):
            with self.assertRaisesRegex(ValueError, 'import digest'):
                site_android.check_imports(dict(measurement, capture=dict(inputs=changed), frozen_imports_sha256=digest))

    def test_timings_require_independent_import_verification(self):
        report = site_android.read_report()
        benchmark = json.loads(site_android.BENCHMARK.read_text())
        for record in (report['measurement'], benchmark):
            del record['frozen_imports_sha256']
        with self.assertRaisesRegex(ValueError, 'import digest'):
            site_android.benchmark_table(report, benchmark)
        for record in (report['measurement'], benchmark):
            record['frozen_imports_sha256'] = '0' * 64
        with self.assertRaisesRegex(ValueError, 'import digest'):
            site_android.benchmark_table(report, benchmark)

    def test_reject_stale_or_incomplete_android_timings(self):
        report = site_android.read_report()
        saved = json.loads(site_android.BENCHMARK.read_text())
        batches = saved['batches']
        samples = saved['samples_ns']
        for change in (dict(verified=saved['verified'] + 1), dict(capture_sha256=''), dict(artifacts={}),
                       dict(frozen_imports_sha256='0' * 64),
                       dict(metric=''), dict(android_inputs={}), dict(batches=batches[::-1]), dict(batches=batches[:-1]),
                       dict(batches=[dict(batches[0], sha256='0' * 64), *batches[1:]]),
                       dict(samples_ns={'native': samples['native']}), dict(median_ns={}),
                       *(dict(samples_ns=dict(samples, portable=values))
                         for values in (samples['portable'][:-1], [True] * 9, [0] * 9, [1.5] * 9))):
            with self.assertRaises(ValueError):
                site_android.benchmark_table(report, dict(saved, **change))
        with self.assertRaises(ValueError):
            site_android.benchmark_table(dict(report, failed=1), saved)
        failure_page = site_android.content(dict(report, failed=1), lambda *args, **kw: '', lambda *args, **kw: '')
        self.assertNotIn('android-sdk-benchmarks', failure_page)

    def test_combined_download_and_rerender(self):
        report = site_android.combined_report()
        base = site_android.sdk_only(report)
        passed = {row['id'] for row in base['results'] if row['status'] == 'pass'}
        for capture in report['captures']:
            for probe in capture['probes'].values():
                passed.update(probe['ids'])
        self.assertGreater(len(passed), base['verified'])
        self.assertEqual(report['verified'], len(passed))
        self.assertEqual(report['total'], base['total'])
        self.assertEqual({r['id'] for r in report['results'] if r['status'] == 'pass'}, passed)
        page = site_android.content(report, lambda *a, **k: '', lambda *a, **k: '')
        self.assertIn(f"{base['verified']:,} passing entries", page)
        self.assertIn('Additional Android comparisons', page)
        with tempfile.TemporaryDirectory() as scratch:
            site = Path(scratch)
            manifest = site / 'assets/android-coverage.json'
            with patch.object(coverage_shards, 'SITE', site), patch.object(site_android, 'REPORT', manifest):
                site_android.publish(report)
                self.assertEqual(coverage_shards.restore(json.loads(manifest.read_text())), report)
                self.assertEqual(site_android.combined_report(), report)
                for path in site.rglob('*.json'):
                    self.assertLessEqual(path.stat().st_size, coverage_shards.LIMIT)
        row = next(r for r in report['results'] if 'capture' in r)
        row['backends']['native'] = 'fail'
        with self.assertRaisesRegex(ValueError, 'Inconsistent Android capture'):
            site_android.sdk_only(report)

    def test_refresh_replaces_old_fixtures_but_still_checks_sdk_probes(self):
        current = site_android.combined_report()
        saved = dict(current, captures=list(current['captures']), results=list(current['results']))
        # Simulate a superseded caller and label in the last download. Neither
        # may be credited to the next measurement or prevent a fresh run.
        saved['captures'][0] = dict(saved['captures'][0], probes={})
        index = next(i for i, row in enumerate(saved['results']) if 'capture' in row)
        saved['results'][index] = dict(saved['results'][index], detail='Old comparison')
        with self.assertRaises(ValueError):
            site_android.sdk_only(saved)
        with patch.object(coverage_shards, 'restore', return_value=saved):
            self.assertEqual(site_android.combined_report(), current)
            # Attributing an SDK pass to a source capture cannot hide it from
            # the independent check of the SDK probe list and totals.
            index = next(i for i, row in enumerate(saved['results'])
                         if row['status'] == 'pass' and 'capture' not in row)
            saved['results'][index] = dict(saved['results'][index], capture='framework')
            saved['sdk_verified'] -= 1
            with self.assertRaisesRegex(ValueError, 'probes do not match'):
                site_android.combined_report()

    def test_capture_does_not_overwrite_a_failure_or_double_count(self):
        capture = json.loads(site_android.BENCHMARK.with_name('android-aosp-framework.json').read_text())
        ids = [key for probe in capture['probes'].values() for key in probe['ids']]
        rows = [dict(id=key, kind='method', status='untested') for key in ids]
        rows[0]['status'] = 'fail'
        rows[1]['status'] = 'pass'
        base = dict(results=rows, verified=1, failed=1, untested=len(ids) - 2, scope='SDK')
        combined = site_android.combine(base, [capture])
        self.assertEqual(combined['verified'], len(ids) - 1)
        self.assertEqual(combined['untested'], 0)
        self.assertEqual(combined['results'][:2], rows[:2])
        with self.assertRaisesRegex(ValueError, 'duplicate Android capture'):
            site_android.combine(base, [capture, capture])
        capture['probes']['ViewSizing']['ids'].reverse()
        with self.assertRaisesRegex(ValueError, 'measured callers'):
            site_android.combine(base, [capture])

    def test_measured_report_round_trip(self):
        report = site_android.read_report()
        with tempfile.TemporaryDirectory() as scratch:
            site = Path(scratch)
            manifest = site / 'assets/android-coverage.json'
            with patch.object(coverage_shards, 'SITE', site), patch.object(site_android, 'REPORT', manifest):
                site_android.publish(report)
                self.assertEqual(site_android.read_report(), report)
                for path in site.rglob('*.json'):
                    self.assertLessEqual(path.stat().st_size, coverage_shards.LIMIT)
                urls = json.loads(manifest.read_text())['shards']
                key = 'probes' if any(p.get('types') for p in report['probes']) else 'results'
                path = site / urls[key][0].lstrip('/').split('?')[0]
                with path.open('ab') as out:
                    out.write(b' ')
                with self.assertRaisesRegex(ValueError, 'digest mismatch'):
                    site_android.read_report()


if __name__ == '__main__':
    unittest.main()
