"""Offline regression checks using saved observations, never publishing them."""

import unittest
from unittest.mock import patch
from pathlib import Path
from tempfile import TemporaryDirectory
import hashlib
import json
import re
import subprocess
from datetime import datetime, timezone

import coverage_validation as evidence
import coverage_profiles
import coverage_shards
import site_coverage as site


class CoverageEvidenceTest(unittest.TestCase):
    def test_retired_inventory_keeps_only_the_original_dated_report_in_ci(self):
        suite = site.read_snapshot('txt')['txt']
        suite['features'].append({'id': 'retired'})
        measured = {'generated_at': '2026-12-15T18:07:50.811Z'}
        cards = {'txt': 'saved score'}
        catalog = {'csv': 'new score'}
        with self.assertRaises(evidence.RetiredInventoryEntries):
            site.expand_for_render(suite, measured, cards, catalog)
        with TemporaryDirectory() as tmp, patch.object(site, 'SITE', Path(tmp)), \
                patch.object(site.site_evidence, 'keep_stale', True):
            page = Path(tmp) / 'coverage/txt.html'
            page.parent.mkdir()
            page.write_text('<h1>TXT</h1><p>saved report</p>')
            self.assertFalse(site.expand_for_render(suite, measured, cards, catalog))
            self.assertEqual(catalog, {'txt': 'saved score', 'csv': 'new score'})
            self.assertIn('Last verified 2026-12-15.', page.read_text())
            self.assertIn('<p>saved report</p>', page.read_text())
            suite['features'].append({'id': 'retired'})
            with self.assertRaisesRegex(ValueError, 'duplicate inventory'):
                site.expand_for_render(suite, measured, cards, catalog)

    def test_changed_sqlite_sources_name_the_report_to_date(self):
        report = 'tests/coverage/databases/sqlite/results.json'
        with patch.object(site.site_evidence, 'keep_stale', True), \
                patch.object(site.site_evidence, 'stale', {}) as stale, \
                patch.object(site.site_databases, 'sha256') as digest:
            digest.return_value.hexdigest.return_value = 'other'
            site.site_databases.sqlite()
            self.assertEqual(list(stale), [report])
            self.assertRegex(site.site_evidence.verified_day(report), r'^\d{4}-\d\d-\d\d$')

    def test_direct2d_requires_compile_and_all_three_runtimes(self):
        suite = site.read_snapshot('direct2d')['direct2d']
        evidence.validate_scores(suite)
        first, *rest = suite['results']
        for key in ('compile', 'zx', 'native', 'portable'):
            targets = dict(first['backends'])
            del targets[key]
            partial = dict(suite, results=[dict(first, backends=targets), *rest])
            partial['summary'] = dict(suite['summary'], backends=evidence.backends(partial))
            with self.subTest(missing=key), self.assertRaisesRegex(ValueError, 'execution targets'):
                evidence.validate_scores(partial)

    def test_complete_unchanged_inventory(self):
        inventory = json.loads((site.ROOT / 'tests/coverage/txt/inventory.json').read_text())
        results = [dict(id=f['id'], feature=f['id'], status='pass') for f in inventory['features']]
        suite = dict(name='txt', sources=inventory['sources'], features=[], results=results, summary={})
        evidence.expand_inventory(suite)
        suite['summary']['inventory_complete'] = False
        evidence.expand_inventory(suite)
        self.assertTrue(suite['summary']['inventory_complete'])
        suite['results'].pop()
        suite['features'][-1].update(cases=[], status='untested')
        evidence.expand_inventory(suite)
        self.assertFalse(suite['summary']['inventory_complete'])

    def saved_inventory(self, snapshot, name):
        measured = snapshot['measurements'][name]
        path = f'tests/coverage/{name}/inventory.json'
        row, = [item for item in measured['inputs'] if item['path'] == path]
        self.assertTrue(row['tracked'])
        self.assertFalse(row['modified'])
        data = subprocess.check_output(['git', 'cat-file', 'blob', measured['commit'] + ':' + path], cwd=site.ROOT)
        self.assertEqual(hashlib.sha256(data).hexdigest(), row['sha256'])
        return json.loads(data)

    def use_saved_ui_inventory(self):
        # Exercise the saved observations against their actual definitions.
        # A retired report must still fail validation for a live publication.
        name = 'react-native'
        snapshot = site.read_snapshot(name)
        inventory = self.saved_inventory(snapshot, name)
        current = evidence.score_inventory
        if inventory['features'] != current(name)['features']:
            with self.assertRaisesRegex(ValueError, 'inventory mismatch'):
                evidence.validate_scores(snapshot[name])
        self.enterContext(patch.object(evidence, 'score_inventory',
                                       lambda key: inventory if key == name else current(key)))

    def test_ui_measurements_check_scores_and_executions(self):
        self.use_saved_ui_inventory()
        for name in sorted(evidence.UI_SUITES):
            snapshot = site.read_snapshot(name)
            suite = snapshot[name]
            measured = snapshot['measurements'][name]
            capture = dict(suite=name, commit=measured['commit'], inputs=measured['inputs'])
            report = dict(format=1, commit=capture['commit'], generated_at=measured['generated_at'])
            evidence.validate(report, suite, capture, capture)
            summary = suite['summary']
            for field, value in [('passed', summary['passed'] + 1), ('backends', {})]:
                changed = dict(suite, summary={**summary, field: value})
                with self.subTest(name=name, field=field), self.assertRaisesRegex(ValueError, 'summary'):
                    evidence.validate(report, changed, capture, capture)
            first, second, *rest = suite['results']
            for changes, reason in [({'id': second['id']}, 'duplicate'),
                                    ({'backends': {}}, 'targets'),
                                    ({'backends': {'native': 'fail'}}, 'targets')]:
                changed = dict(suite, results=[{**first, **changes}, second, *rest])
                with self.subTest(name=name, changes=changes), self.assertRaisesRegex(ValueError, reason):
                    evidence.validate(report, changed, capture, capture)

    def test_ui_comparisons_require_each_execution_target(self):
        for name in sorted(evidence.UI_COMPARISONS):
            suite = site.read_snapshot(name)[name]
            evidence.validate_scores(suite)
            samples = {tuple(sorted(row['backends'])): row for row in suite['results']}
            for targets, row in samples.items():
                for target in targets:
                    with self.subTest(name=name, case=row['id'], missing=target):
                        self.assertEqual(set(targets), evidence.ui_targets(name, row['id']))
                        incomplete = dict(row['backends'])
                        del incomplete[target]
                        broken = dict(suite, results=[dict(row, backends=incomplete)])
                        with self.assertRaisesRegex(ValueError, 'execution targets'):
                            evidence.validate_scores(broken)

    def test_ui_publication_rejects_inflated_pass_count(self):
        self.use_saved_ui_inventory()
        from unittest.mock import patch
        suites = [site.read_snapshot(name)[name] for name in sorted(evidence.UI_REPORTS)]
        report = dict(commit=site.git('rev-parse', 'HEAD'), suites=suites)
        with patch.object(site, 'SUITES', evidence.UI_REPORTS):
            evidence.validate_publication(report)
            for suite in suites:
                suite['summary']['passed'] += 1
                with self.subTest(name=suite['name']), self.assertRaisesRegex(ValueError, 'summary'):
                    evidence.validate_publication(report)
                suite['summary']['passed'] -= 1

    def test_react_requires_one_execution_and_matching_observations(self):
        suite = site.read_snapshot('react')['react']
        row = next(r for r in suite['results'] if r['status'] == 'pass')
        for targets in [{'compile': 'pass'}, {'compile': 'pass', 'browser': 'pass', 'native': 'pass'},
                        {'compile': 'pass', 'browser': 'fail'}]:
            with self.subTest(targets=targets), self.assertRaisesRegex(ValueError, 'targets'):
                evidence.validate_ui_result('react', dict(row, backends=targets))
        with self.assertRaisesRegex(ValueError, 'reference comparison'):
            evidence.validate_ui_result('react', dict(row, actual=row['actual'] + ['unexpected']))
        for targets in [{'compile': 'fail'}, {'compile': 'pass', 'browser': 'fail'},
                        {'compile': 'pass', 'native': 'fail'}]:
            evidence.validate_ui_result('react', dict(row, status='fail', backends=targets))

    def test_component_pass_requires_matching_observations(self):
        self.use_saved_ui_inventory()
        for name in ('mui', 'react-native', 'x-charts'):
            suite = site.read_snapshot(name)[name]
            row, *rest = suite['results']
            for changes, reason in [({'backends': {'compile': 'pass'}}, 'targets'),
                                    ({'backends': {'compile': 'pass', 'native': 'pass'}}, 'targets'),
                                    ({'actual': row['actual'] + ['unexpected']}, 'reference comparison'),
                                    ({'actual': [], 'expected': []}, 'reference comparison'),
                                    ({'actual': [None], 'expected': [None]}, 'reference comparison')]:
                with self.subTest(name=name, changes=changes), self.assertRaisesRegex(ValueError, reason):
                    evidence.validate_scores(dict(suite, results=[{**row, **changes}, *rest]))

    def test_cui_distinguishes_engine_from_browser_bindings(self):
        for feature, target, wrong in [('upstream/cui_init', 'native', 'browser'), ('create', 'browser', 'native')]:
            for status in ('pass', 'fail'):
                row = dict(id='probe', feature=feature, status=status)
                evidence.validate_ui_result('cui', dict(row, backends={target: status}))
                with self.assertRaisesRegex(ValueError, 'targets'):
                    evidence.validate_ui_result('cui', dict(row, backends={wrong: status}))

    def test_partial_document_report(self):
        from unittest.mock import Mock, patch
        report = Mock()
        report.read_text.return_value = json.dumps({'suites': [{'name': 'txt'}]})
        with patch.object(site, 'write_suite') as write:
            with self.assertRaisesRegex(ValueError, 'complete coverage:documents'):
                site.update_documents(report)
            write.assert_not_called()

    def test_single_document_requires_explicit_matching_reader_and_current_inputs(self):
        saved = site.read_snapshot('txt')
        suite = dict(saved['txt'], measurement=saved['measurements']['txt'])
        suite['measurement']['inputs'][0]['sha256'] = '0' * 64
        with TemporaryDirectory() as directory, patch.object(site, 'write_suite') as write:
            report = Path(directory) / 'report.json'
            for rows, name in [([suite], 'pdf'), ([suite, suite], 'txt'), ([{'name': 'react'}], 'react')]:
                report.write_text(json.dumps({'suites': rows}))
                with self.assertRaisesRegex(ValueError, 'Expected a single'):
                    site.update_documents(report, name)
            report.write_text(json.dumps({'suites': [suite]}))
            with self.assertRaisesRegex(ValueError, 'txt: changed input'):
                site.update_documents(report, 'txt')
            write.assert_not_called()

    def test_pdf_distinguishes_page_results_from_structure_only(self):
        suite = dict(name='pdf', features=[
            dict(status='pass', cases=['structure/font', 'font/render', 'font/text']),
            dict(status='pass', cases=['structure/color']),
            dict(status='pass', cases=['reader/range']),
            dict(status='fail', cases=['image/render']),
            dict(status='untested', cases=[]),
        ])
        text = evidence.provenance(suite, dict(commit='1' * 40, generated_at='2026-12-26'))
        self.assertIn('Page tests passed for 2 features', text)
        self.assertIn('Another 1 passed only PDF object structure checks', text)
        self.assertNotIn('These checks measure behavior', text)

    def test_document_pages(self):
        catalog = (site.SITE / 'coverage.html').read_text()
        sitemap = (site.SITE / 'sitemap.xml').read_text()
        for name in (*site.DOCUMENT_FORMATS, 'commonmark', 'gfm', 'csv', 'tsv', 'xlsx', 'ods'):
            with self.subTest(name=name):
                self.assertIn(f'href="/coverage/{name}"', catalog)
                self.assertIn(f'/coverage/{name}</loc>', sitemap)
                snapshot = site.read_snapshot(name)
                suite = snapshot[name]
                evidence.validate_scores(suite)
                self.assertTrue(snapshot['measurements'][name]['artifacts'])
                self.assertTrue(suite['results'])
                self.assertEqual(suite['summary']['inventory_complete'],
                                 all(f['status'] == 'pass' for f in suite['features']))
                suite['results'][0]['backends'] = {}
                with self.assertRaises(ValueError):
                    evidence.validate_scores(suite)

    def test_shard_boundaries_and_integrity(self):
        from unittest.mock import patch
        rows = [{'id': f'é{n}'} for n in range(20)]
        with patch.object(coverage_shards, 'LIMIT', 35):
            parts = list(coverage_shards.chunks(rows))
        self.assertGreater(len(parts), 1)
        self.assertTrue(all(len(part) <= 35 for part in parts))
        files = {str(i): part for i, part in enumerate(parts)}
        urls = [f'/{key}?v={hashlib.sha256(data).hexdigest()[:16]}' for key, data in files.items()]
        manifest = {'shards': {'features': urls, 'results': []}}
        restored = coverage_shards.restore(dict(manifest), files.__getitem__)
        self.assertEqual(restored, {'features': rows, 'results': []})
        files['0'] = b'[]'
        with self.assertRaisesRegex(ValueError, 'digest mismatch'):
            coverage_shards.restore(dict(manifest), files.__getitem__)

    def test_coverage_publish_sizes(self):
        # Include unpublished coverage shards, but keep unrelated ignored gallery
        # builds out of the size budget for checked-in site content.
        paths = site.git('ls-files', '-z', '--cached', '--others', '--exclude-standard', '--', 'site')
        for relative in paths.rstrip('\0').split('\0'):
            path = site.ROOT / relative
            self.assertLess(path.stat().st_size, 5_000_000, path)
        for page in (site.SITE / 'coverage').glob('*.html'):
            html = page.read_text()
            if 'class="feature-explorer"' not in html:
                continue
            snapshot = json.loads(html.split('id="snapshot-data">')[1].split('</script>')[0])
            if page.stem == 'android':
                report = site.site_android.read_report()
                self.assertEqual(len(report['results']), report['total'])
                continue
            suite = snapshot[page.stem]
            self.assertNotIn('features', suite)
            self.assertNotIn('results', suite)
            coverage_shards.restore(suite)
            self.assertEqual(len(suite['features']), suite['summary']['features'], page)

    def archived_javascript(self):
        # The saved run used an earlier Test262 eligibility list. Recover the
        # exact reference from the report and check it against its input hash.
        # Only the offline tests use it. A live run must use the current profile.
        suite = site.read_snapshot('javascript')['javascript']
        inputs = suite['measurement']['capture']['inputs']
        path = 'tests/coverage/javascript/inventory.json'
        digest, = [row['sha256'] for row in inputs if row['path'] == path]
        inventory = evidence.score_inventory('javascript')
        inventory.update(sources=suite['sources'], excluded=suite['excluded'], features=[
            {k: v for k, v in f.items() if k not in ('status', 'cases')} for f in suite['features']])
        encoded = (json.dumps(inventory, indent=2) + '\n').encode()
        self.assertEqual(hashlib.sha256(encoded).hexdigest(), digest)
        return suite, inventory

    def test_live_scores_require_current_profile(self):
        suite, inventory = self.archived_javascript()
        if inventory != evidence.score_inventory('javascript'):
            with self.assertRaisesRegex(ValueError, 'inventory mismatch'):
                evidence.validate_scores(suite)
        else:
            evidence.validate_scores(suite)

    def test_full_inventory_rings(self):
        shared = None
        for name in ('javascript', 'typescript'):
            if name == 'javascript':
                suite, inventory = self.archived_javascript()
                with patch.object(evidence, 'score_inventory', return_value=inventory):
                    evidence.validate_scores(suite)
            else:
                suite = site.read_snapshot(name)[name]
                evidence.expand_inventory(suite)
                evidence.validate_scores(suite)
            rows = suite['features']
            api = {f['id'] for f in rows if f['id'].startswith('library/')}
            if shared is not None:
                self.assertEqual(shared, api)
            shared = api
            self.assertEqual(len(api), 13313)
            self.assertEqual(len([f for f in rows if f['category'] == 'Console']), 21)
            self.assertTrue({'library/console', 'library/console.log', 'library/console.warn',
                             'library/console.timeEnd', 'library/Math.abs', 'library/globalThis', 'library/undefined'} <= api)
            for row in rows:
                if not row['cases']:
                    self.assertEqual(row['status'], 'untested')
            counts = site.catalog_counts(name, suite)
            self.assertEqual(sum(counts), len(rows))
            self.assertLess(counts[0], len(rows))
            for card in (site.catalog_suite_card(name, suite), site.card(name, suite, detail=True)):
                self.assertIn(f'{counts[0]:,} passed, {counts[1]:,} failing, {counts[2]:,} untested', card)
                self.assertNotIn('>100%<', card)
            if name == 'javascript':
                self.assertEqual(evidence.corpus_counts(suite), (53999, 294))
                self.assertEqual(len(rows), 54293 + len(api))
            else:
                self.assertEqual(suite['categories']['Conformance files']['total'], 5908)

    def test_language_cards_match_saved_runs(self):
        index = ' '.join((site.SITE / 'coverage.html').read_text().split())
        for name in site.GROUPS['languages'][1]:
            with self.subTest(name=name):
                snapshot = site.read_snapshot(name)
                suite, measured = snapshot[name], snapshot['measurements'][name]
                card = index.split(f'id="{name}-card"', 1)[1].split('</article>', 1)[0]
                if name == 'go':
                    suite, _ = site.go_inventory(suite)
                passed, failed, untested = site.catalog_counts(name, suite)
                self.assertIn(f'{passed:,} passed, {failed:,} failing, {untested:,} untested', card)
                scope, = re.findall(r'<small\s*>([^<]*)</small\s*>', card)
                if suite.get('previous_inventory'):
                    self.assertIn('Inventory only', scope)
                else:
                    kind = 'Archived' if measured.get('archived_toolchain') else 'Measured'
                    self.assertIn(f"{kind} {measured['generated_at'][:10]}", scope)
                if name == 'typescript':
                    self.assertIn('TypeScript ' + suite['inventory_version'], scope)
                if name == 'lua':
                    self.assertIn(site.lua_references(suite)[1], scope)

    def test_focused_language_catalog(self):
        from unittest.mock import patch
        catalog = site.saved_catalog()
        with patch.object(site, 'write_page') as write:
            site.write_catalog(catalog)
            self.assertEqual(write.call_count, 1)
            self.assertEqual(write.call_args.args[0], '')
            for name in (*site.GROUPS['languages'][1], 'datetime', 'x-charts'):
                self.assertEqual(write.call_args.args[3].count(f'id="{name}-card"'), 1)
            del catalog['typescript']
            with self.assertRaisesRegex(ValueError, 'one category'):
                site.write_catalog(catalog)

    def test_format_cards_match_saved_results(self):
        index = ' '.join((site.SITE / 'coverage.html').read_text().split())
        for name in site.GROUPS['formats'][1]:
            with self.subTest(name=name):
                suite = site.read_snapshot(name)[name]
                passed, failed, untested = site.catalog_counts(name, suite)
                title = index.split(f'<title id="{name}-diagram-title">', 1)[1].split('</title>', 1)[0]
                self.assertIn(f'{passed:,} passed, {failed:,} failing, {untested:,} untested', title)

    def test_all_saved_surfaces(self):
        for path in sorted((site.ROOT / 'tests/coverage').glob('*/inventory.json')):
            name = path.parent.name
            with self.subTest(name=name):
                inventory = json.loads(path.read_text())
                if name == 'databases':
                    self.assertEqual(inventory.keys(), site.site_databases.inventory.SOURCES.keys())
                    calls = set()
                    for key, client in inventory.items():
                        suite = site.read_snapshot(key)[key]
                        site.site_assembly.validate(suite)
                        ids = [fn for fn, _ in client['functions']]
                        self.assertCountEqual([f['id'] for f in suite['features']], ids)
                        self.assertEqual(suite['source_sha256'], client['sha256'])
                        calls.update(f'{key}/{fn}' for fn in ids)
                    suite = site.read_snapshot('database-calls')['database-calls']
                    site.site_assembly.validate(suite)
                    self.assertEqual({f['id'] for f in suite['features']}, calls)
                    continue
                data = site.read_snapshot(name)
                suite = data[name]
                try:
                    evidence.expand_inventory(suite)
                except evidence.RetiredInventoryEntries:
                    if name != 'react-native':
                        raise
                    inventory = self.saved_inventory(data, name)
                    evidence.validate_inventory(suite, inventory)
                self.assertEqual({f['id'] for f in suite['features']},
                                 {f['id'] for f in inventory['features']})
                self.assertEqual(sum(site.catalog_counts(name, suite)), len(inventory['features']))
                self.assertFalse(any(f['status'] == 'pass' and not f['cases'] for f in suite['features']))

    def test_unbacked_library_pass(self):
        suite = site.read_snapshot('three')['three']
        evidence.expand_inventory(suite)
        feature = next(f for f in suite['features'] if f['status'] == 'pass')
        suite['results'] = [row for row in suite['results'] if row['feature'] != feature['id']]
        feature['cases'] = []
        with self.assertRaisesRegex(ValueError, 'inconsistent feature'):
            evidence.expand_inventory(suite)

    def test_profile_denominators(self):
        profiles = site.evidence_ui.profiles()
        for key, total in [('async', 54293), ('throws', 54293), ('parse', 54293),
                           ('ts-corpus', 5908), ('diagnostics', 5908), ('properties', 842)]:
            counts = coverage_profiles.counts(profiles[key])
            self.assertEqual(counts['total'], total)
            self.assertEqual(counts['untested'], total - counts['passed'] - counts['failing'])
        samples = site.evidence_ui.samples()
        for key, total in [('test262', 54293), ('typescript', 5908), ('css', 59582), ('html', 17758)]:
            self.assertEqual(coverage_profiles.counts(samples[key][1])['total'], total)

    def test_pinned_members(self):
        for name, keys in {
            'react': {'react-dom/client.createRoot', 'react-dom/server.renderToString',
                      'react/jsx-runtime.jsx', 'useState', 'Children.map'},
            'cui': {'upstream/cui_create', 'upstream/CUI_ICON_CHECK', 'upstream/cui_vec2.x'},
            'three': {'Vector3.instance.x', 'Vector3.prototype.add'},
            'java': {'jdk/java.io.PrintStream.println(java.lang.String)'},
            'python': {'builtin.help', 'builtin.__import__', 'stdlib.math.cos'},
            'lua': {'library/bit.bxor', 'library/ffi.cast'},
            'c': {'api/stdio.h/printf', 'api/stdint.h/uint32_t', 'api/math.h/sinf'},
        }.items():
            inventory = json.loads((site.ROOT / 'tests/coverage' / name / 'inventory.json').read_text())
            self.assertLessEqual(keys, {row['id'] for row in inventory['features']})

    def test_export_names_do_not_prove_behavior(self):
        entries = json.loads((site.ROOT / 'tests/coverage/compatibility/exports.json').read_text())
        native = next(entry for entry in entries if entry['name'] == 'react-native')
        self.assertIn('Alert.alert', native['members'])
        self.assertIn('ViewProps.style', native['members'])
        self.assertEqual(len(native['exports']) + len(native['members']), 5138)
        dom = [entry for entry in entries if entry['name'].startswith('react-dom')]
        self.assertEqual(sum(len(entry['exports']) for entry in dom), 31)
        report = dict(version=native['version'], entries=[native], missing=1,
                      absent=['missing'], exposed=['exported'], members=['declaration'])
        card = site.catalog_export_card('react-native', 'React Native', report)
        self.assertIn('0 passed, 1 failing, 2 untested', card)

    def test_export_card_reads_measured_behavior(self):
        entry = dict(name='react-dom', version='19.3.1', file='index.js', exports=[])
        report = dict(version='19.3.1', entries=[entry], missing=1, absent=['react-dom.gone'],
                      exposed=['react-dom.good', 'react-dom.bad', 'react-dom.new'], members=[])
        suite = dict(sources=[dict(name='react-dom index.js', version='19.3.1')],
                     features=[dict(id='react-dom.good', status='pass'),
                               dict(id='react-dom.bad', status='fail')])
        card = site.catalog_export_card('react-dom', 'React DOM', report, suite)
        self.assertIn('1 passed, 2 failing, 1 untested', card)
        with self.assertRaisesRegex(ValueError, 'does not cover version'):
            site.catalog_export_card('react-dom', 'React DOM', dict(report, version='20.0.0'), suite)

    def test_incomplete_cannot_round_to_complete(self):
        self.assertNotIn('>100%<', site.coverage_ring('partial', 'Partial', (99999, 0, 1)))

    def test_declaration_only(self):
        case = dict(status='pass', backends={'reference': 'pass', 'ziran': 'pass'})
        self.assertEqual(evidence.feature_status('typescript', 'library/console.log', [case]), 'untested')

    def test_backend_counts_preserve_sparse_outcomes(self):
        suite = {'results': [
            {'backends': {'zx': 'pass', 'native': 'reject'}},
            {'backends': {'zx': 'pass', 'native': 'unknown'}},
            {'backends': {'zx': 'fail', 'native': 'unresolved'}},
            {},
        ]}
        self.assertEqual(evidence.backends(suite), {
            'zx': {'passed': 2, 'failed': 1},
            'native': {'passed': 0, 'failed': 0, 'rejected': 1, 'unresolved': 2},
        })

    def test_rejection_credit(self):
        suite = site.read_snapshot('typescript')['typescript']
        observations = [r['backends']['ziran'] for r in suite['results'] if 'ziran' in r['backends']]
        counts = evidence.backends(suite)['ziran']
        self.assertEqual(counts['passed'], observations.count('pass'))
        self.assertEqual(counts.get('rejected', 0), observations.count('reject'))

    def test_typescript_console_evidence(self):
        suite = site.read_snapshot('typescript')['typescript']
        evidence.expand_inventory(suite)
        evidence.validate_scores(suite)
        console = {r['id']: r for r in suite['results'] if r['id'].startswith('console/')}
        first, second = console['console/console'], console['console/log']
        # Keep the feature lists and all counts internally consistent while
        # attributing each observation to the wrong stream comparison.
        first['id'], second['id'] = second['id'], first['id']
        for feature in suite['features']:
            if feature['id'] in (first['feature'], second['feature']):
                feature['cases'] = [r['id'] for r in suite['results'] if r['feature'] == feature['id']]
        with self.assertRaisesRegex(ValueError, 'TypeScript console'):
            evidence.validate_scores(suite)

    def test_typescript_conformance_evidence(self):
        suite = site.read_snapshot('typescript')['typescript']
        cases = [r for r in suite['results'] if r['id'].startswith('conformance/')]
        for row in cases:
            evidence.validate_ts_conformance(row)
        accepted = next(r for r in cases if r['expected'] == 'accept' and r['status'] == 'pass')
        rejected = next(r for r in cases if r['expected'] != 'accept' and r['status'] == 'pass')
        for bad in [dict(accepted, observed='TS2322'), dict(rejected, observed=None),
                    dict(accepted, feature=rejected['feature']), dict(rejected, status='fail'),
                    dict(rejected, backends=accepted['backends'])]:
            with self.subTest(case=bad['id']), self.assertRaisesRegex(ValueError, 'conformance'):
                evidence.validate_ts_conformance(bad)

    def test_typescript_project_diagnostics(self):
        def project(expected, observed, reference, status):
            return dict(id='conformance/project.ts', feature='tests/cases/conformance/project.ts',
                        expected=expected, observed=observed, status=status,
                        backends={'reference': reference, 'ziran': reference if status == 'pass' else 'fail'})

        accept = 'lib/a.mts: accept, b.cts: accept'
        reject = 'lib/a.mts: accept, b.cts: TS2307'
        imported = 'lib/a.mts: accept, b.cts: lib/a.mts TS2307'
        evidence.validate_ts_conformance(project(accept, accept, 'pass', 'pass'))
        evidence.validate_ts_conformance(project(reject, reject, 'reject', 'pass'))
        evidence.validate_ts_conformance(project(reject, imported, 'reject', 'fail'))
        for bad in [project(reject, imported, 'reject', 'pass'),
                    project(reject, reject, 'pass', 'pass'),
                    project(accept, 'b.cts: accept, lib/a.mts: accept', 'pass', 'fail'),
                    project(reject, 'lib/a.mts: accept', 'reject', 'fail')]:
            with self.subTest(row=bad), self.assertRaisesRegex(ValueError, 'conformance'):
                evidence.validate_ts_conformance(bad)
        for bad in ['a.ts: accept, a.ts: accept', '../a.ts: accept, b.cts: accept',
                    'a.ts: accept, b.cts: unclassified rejection', imported, 'a.ts: accept']:
            with self.subTest(text=bad), self.assertRaisesRegex(ValueError, 'conformance'):
                evidence.validate_ts_conformance(project(bad, bad, 'reject', 'pass'))

    def test_lua_references_and_totals(self):
        suite = site.read_snapshot('lua')['lua']
        self.assertIn('Lua 5.1 + LuaJIT 2.1.1737090214', site.catalog_suite_card('lua', suite))
        for feature in suite['features']:
            feature['status'] = 'fail' if feature['category'] == 'LuaJIT' else 'pass'
        summary = site.lua_breakdown(suite)
        self.assertIn('Lua 5.1 manual (Lua 5.1.5)</strong> · 266 / 266 passed', summary)
        self.assertIn('LuaJIT 2.1.1737090214 extensions</strong> · 0 / 73 passed · 73 failing', summary)

    def test_inconsistent_observations(self):
        suite = site.read_snapshot('lua')['lua']
        evidence.expand_inventory(suite)
        evidence.validate_scores(suite)
        row = next(r for r in suite['results'] if r['status'] == 'pass')
        row['backends']['portable'] = 'unresolved'
        suite['summary']['backends'] = evidence.backends(suite)
        with self.assertRaisesRegex(ValueError, 'unsupported outcome'):
            evidence.validate_scores(suite)

    def test_corpus_exclusions(self):
        suite = site.read_snapshot('javascript')['javascript']
        evidence.expand_inventory(suite)
        evidence.corpus_counts(suite)
        suite['sampling']['excluded_files'] += 1
        with self.assertRaisesRegex(ValueError, 'exclusion counts'):
            evidence.corpus_counts(suite)

    def test_test262_case_identity(self):
        suite = site.read_snapshot('javascript')['javascript']
        evidence.expand_inventory(suite)
        rows = suite['results']
        first, second = [r for r in rows if r['id'].startswith('test/')][:2]
        excluded = next(f['id'] for f in suite['features']
                        if f['id'].startswith('test/') and f['category'] == 'Outside adapter')
        swapped = {first['id']: second['id'], second['id']: first['id']}
        for label, results in [
                ('swapped', [dict(r, id=swapped.get(r['id'], r['id'])) for r in rows]),
                ('excluded', [dict(r, id=excluded, feature=excluded) if r is first else r for r in rows]),
                ('duplicate', rows + [first])]:
            with self.subTest(label=label), self.assertRaisesRegex(ValueError, 'Test262 case mapping'):
                evidence.corpus_counts(dict(suite, results=results))

    def test_test262_syntax_evidence(self):
        row = dict(id='test/parse-error.js', status='pass', expected='SyntaxError',
                   detail='TS1005 at 3:7', backends={'reference': 'reject', 'compiler': 'reject'})
        codes = set(json.loads((site.ROOT / 'tests/coverage/javascript/syntax.json').read_text()))
        evidence.validate_script_rejection(row, codes)
        for detail in ('TS2339 at 3:7', 'TS2699 at 3:7'):
            evidence.validate_script_rejection(dict(row, detail=detail), codes)
        for change in [dict(assertions={}), dict(detail='TS2307 at 1:2'), dict(detail='timeout'),
                       dict(expected='TypeError'), dict(backends={'compiler': 'reject'}),
                       dict(backends={'reference': 'reject', 'compiler': 'fail'}),
                       dict(backends=dict.fromkeys(('zx', 'portable', 'native'), 'pass'))]:
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, 'syntax rejection'):
                evidence.validate_script_rejection(dict(row, **change), codes)

    def test_test262_resolution_evidence(self):
        row = dict(id='test/modules/main.js', status='pass', expected='SyntaxError',
                   backends={'reference': 'reject', 'compiler': 'reject'})
        codes = {1005}
        for detail in ['Export x in test/modules/main.js at 1:10',
                       'Dependency test/modules/bad_FIXTURE.js TS1005 at 4:1',
                       'JSON test/modules/bad_FIXTURE.json at 4']:
            result = dict(row, detail=detail)
            evidence.validate_script_rejection(result, codes, resolution=True)
            with self.assertRaisesRegex(ValueError, 'syntax rejection'):
                evidence.validate_script_rejection(result, codes)
        for detail in ['TS1005 at 1:1', 'Dependency test/modules/main.js TS1005 at 1:1',
                       'Dependency test/bad.js TS2307 at 1:1', 'JSON test/../bad.json at 0',
                       'Export x in test/./bad.js at 1:1', 'Export x in test/bad.js at 0:1']:
            with self.subTest(detail=detail), self.assertRaisesRegex(ValueError, 'syntax rejection'):
                evidence.validate_script_rejection(dict(row, detail=detail), codes, resolution=True)
        for change in [dict(assertions={}), dict(status='fail'), dict(expected='TypeError'),
                       dict(backends=dict.fromkeys(('zx', 'portable', 'native'), 'pass'))]:
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, 'syntax rejection'):
                evidence.validate_script_rejection(dict(result, **change), codes, resolution=True)

    def test_javascript_runtime_denominator(self):
        suite = dict(name='javascript', sampling={'selected': 4}, features=[
            dict(id='test/parse.js', category='Syntax errors'),
            dict(id='test/link.js', category='Module resolution errors'),
            dict(id='test/other.js', category='Module resolution errors'),
            dict(id='test/run.js', category='language')], results=[
            dict(id='test/parse.js', status='pass'), dict(id='test/link.js', status='pass'),
            dict(id='test/other.js', status='fail'),
            dict(id='test/run.js', status='pass', assertions=dict(zx=3, native=3, portable=3))])
        text = site.javascript_assertions(suite)
        self.assertIn('1 / 1 selected runtime files', text)
        self.assertIn('1 of 1 separate syntax rejection checks', text)
        self.assertIn('1 of 2 separate module resolution rejection checks', text)
        self.assertIn('3 assertions', text)

    def test_javascript_api_evidence(self):
        targets = dict.fromkeys(('zx', 'native', 'portable'), 'pass')
        row = dict(id='api/array-map', feature='library/Array.map', reference='node',
                   expected='2,4', status='pass', backends=targets)
        evidence.validate_javascript_api(row)
        for failure in [{'compile': 'fail'}, dict(targets, portable='fail')]:
            evidence.validate_javascript_api(dict(row, status='fail', backends=failure))
        for change in [dict(id='array-map'), dict(reference='zx'), dict(expected=None),
                       dict(status='fail'), dict(backends={'zx': 'pass'}),
                       dict(status='fail', backends={}), dict(backends=dict(targets, native='fail'))]:
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, 'JavaScript API'):
                evidence.validate_javascript_api(dict(row, **change))
        console = dict(id='console/log', feature='library/console.log', status='pass', backends={'zx': 'pass'})
        evidence.validate_javascript_api(console)
        for change in [dict(feature='library/console.warn'), dict(backends={'zx': 'fail'}),
                       dict(id='console/timeEnd', feature='library/console.timeEnd')]:
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, 'JavaScript API'):
                evidence.validate_javascript_api(dict(console, **change))

    def test_test262_timeout_evidence(self):
        # The compiler timeout produced no counts. The three ZX timeouts
        # retained native and portable counts but cannot establish a pass.
        suite, inventory = self.archived_javascript()
        self.enterContext(patch.object(evidence, 'score_inventory', return_value=inventory))
        rows = {row['id']: row for row in suite['results']}
        for name, count in [
                ('language/statements/for-of/int32array-mutate.js', 5),
                ('built-ins/Array/prototype/reduceRight/15.4.4.22-4-12.js', 1),
                ('built-ins/Temporal/PlainTime/prototype/equals/argument-string-unknown-annotation.js', 13),
                ('built-ins/Temporal/PlainDateTime/prototype/microsecond/prop-desc.js', 4)]:
            row = rows['test/' + name]
            self.assertEqual(row['expected'], str(count))
            self.assertEqual(row['status'], 'pass', name)
            self.assertEqual(row['assertions'], dict.fromkeys(('zx', 'portable', 'native'), count), name)
        row = next(r for r in rows.values() if 'assertions' in r and r['status'] == 'pass')
        counts = row['assertions']
        for invalid in [None, {}, {k: v for k, v in counts.items() if k != 'zx'},
                        dict(counts, native=counts['native'] + 1), dict(counts, zx=True)]:
            row['assertions'] = invalid
            with self.subTest(counts=invalid), self.assertRaisesRegex(ValueError, 'Test262 assertion'):
                evidence.validate_scores(suite)
        row['assertions'] = counts
        row['expected'] = str(counts['zx'] + 1)
        with self.assertRaisesRegex(ValueError, 'Test262 assertion'):
            evidence.validate_scores(suite)

    def test_three_math_inputs(self):
        paths = {item['path'] for item in site.capture('three')['inputs']}
        self.assertIn('modules/color/ziran_color.h', paths)
        for header in ('random.h', 'ziran_math.h', 'ziran_rotation3.h', 'ziran_vector.h', 'ziran_vector3.h'):
            self.assertIn('modules/math/' + header, paths)

    def test_headless_coverage_inputs(self):
        for name in ('ip', 'tcpip', 're', 'requests'):
            with self.subTest(name=name):
                paths = {item['path'] for item in site.capture(name)['inputs']}
                self.assertIn('src/zx/ui/timers.c', paths)
                self.assertIn('src/zx/runner.c', paths)
                self.assertNotIn('src/zx/ui/pointer.c', paths)
                self.assertNotIn('src/zx/ui/view.c', paths)

    def test_network_and_text_execution_targets(self):
        for name in ('ip', 'tcpip', 're', 'requests'):
            with self.subTest(name=name):
                suite = site.read_snapshot(name)[name]
                evidence.validate_scores(suite)
                suite['results'][0]['backends'].popitem()
                with self.assertRaisesRegex(ValueError, 'execution targets'):
                    evidence.validate_scores(suite)

    def test_math_snapshots_require_every_backend_and_unchanged_modules(self):
        for name in ('random', 'numpy'):
            with self.subTest(name=name):
                suite = site.read_snapshot(name)[name]
                evidence.validate_scores(suite)
                baseline = site.validated_capture(suite)
                current = dict(baseline, commit=site.git('rev-parse', 'HEAD'))
                self.assertTrue(evidence.archived_toolchain(suite, baseline, current))
                for prefix in ('tests/coverage/pylibs/', 'modules/'):
                    inputs = [row for row in current['inputs'] if not row['path'].startswith(prefix)]
                    self.assertFalse(evidence.archived_toolchain(suite, baseline, dict(current, inputs=inputs)))
                suite['results'][0]['backends'].pop('java-zx')
                with self.assertRaisesRegex(ValueError, 'execution targets'):
                    evidence.validate_scores(suite)

    def test_runtime_pins_are_historical_and_cannot_replace_tested_modules(self):
        suite = site.read_snapshot('random')['random']
        baseline = site.validated_capture(suite)
        with self.assertRaisesRegex(ValueError, 'require --archive'):
            evidence.validate({}, suite, baseline, baseline, runtime_revisions={'lua': '0' * 40})
        for module in ('numpy', 'math', 'python-statistics', '../lua'):
            with self.assertRaisesRegex(ValueError, 'runtime selection'):
                evidence.historical_runtimes(suite, baseline, {module: '0' * 40})
        suite['measurement']['frozen_imports_sha256'] = '0' * 64
        with self.assertRaisesRegex(ValueError, 'import digest'):
            evidence.historical_runtimes(suite, baseline, {'lua': '0' * 40})

    def test_love_requires_both_hosts_and_recounts_passes(self):
        snapshot = site.read_snapshot('love')
        suite = snapshot['love']
        measured = snapshot['measurements']['love']
        baseline = dict(suite='love', commit=measured['commit'], inputs=measured['inputs'])
        report = dict(format=1, commit=baseline['commit'], generated_at=measured['generated_at'])
        evidence.validate(report, suite, baseline, baseline)
        first, *rest = suite['results']
        for host in ('native Lua/C', 'browser C/Wasm'):
            for state in (None, 'fail', 'unresolved'):
                targets = dict(first['backends'])
                if state is None:
                    del targets[host]
                else:
                    targets[host] = state
                partial = dict(suite, results=[dict(first, backends=targets), *rest])
                with self.subTest(host=host, state=state), self.assertRaisesRegex(ValueError, 'execution targets'):
                    evidence.validate(report, partial, baseline, baseline)
        inflated = dict(suite['summary'], passed=suite['summary']['passed'] + 1)
        with self.assertRaisesRegex(ValueError, 'inconsistent summary'):
            evidence.validate(report, dict(suite, summary=inflated), baseline, baseline)

    def test_libgdx_requires_the_pinned_inventory_and_observations(self):
        suite = site.read_snapshot('libgdx')['libgdx']
        evidence.validate_scores(suite)
        with self.assertRaisesRegex(ValueError, 'inventory mismatch'):
            evidence.validate_scores(dict(suite, features=suite['features'][:-1]))
        with self.assertRaisesRegex(ValueError, 'replay'):
            evidence.validate_scores(dict(suite, replay=dict(suite['replay'], checkpoints=53)))
        summary = suite['summary']
        with self.assertRaisesRegex(ValueError, 'inconsistent summary'):
            evidence.validate_scores(dict(suite, summary=dict(summary, tested_features=summary['tested_features'] + 1)))
        first, *rest = suite['results']
        for status in (None, 'fail'):
            targets = dict(first['backends'])
            if status is None:
                del targets['Java on web']
            else:
                targets['Java on web'] = status
            with self.assertRaisesRegex(ValueError, 'execution targets'):
                evidence.validate_scores(dict(suite, results=[dict(first, backends=targets), *rest]))
        with self.assertRaisesRegex(ValueError, 'case ID'):
            evidence.validate_scores(dict(suite, results=[dict(first, id='other/1'), *rest]))
        claimed = next(f for f in suite['features'] if f['id'] == first['feature'])
        claimed.update(cases=[], status='pass')
        with self.assertRaisesRegex(ValueError, 'inconsistent feature'):
            evidence.validate_scores(dict(suite, results=[r for r in rest if r['feature'] != claimed['id']]))

    def test_standalone_runs_only_allow_an_unrelated_descendant_commit(self):
        for name in ('cui', 'libgdx', 'love', 'mui'):
            with self.subTest(suite=name):
                self.check_standalone_capture(name)

    def check_standalone_capture(self, name):
        snapshot = site.read_snapshot(name)
        suite = snapshot[name]
        measured = snapshot['measurements'][name]
        baseline = dict(suite=name, commit=measured['commit'], inputs=measured['inputs'])
        report = dict(format=1, commit=baseline['commit'], generated_at=measured['generated_at'])
        current = dict(baseline, commit=site.git('rev-parse', 'HEAD'))
        evidence.validate(report, suite, baseline, current)
        self.assertEqual(baseline['commit'], measured['commit'])
        self.assertFalse(evidence.same_standalone_inputs(suite, current, baseline))
        self.assertFalse(evidence.same_standalone_inputs(dict(name='java'), baseline, current))
        with self.assertRaisesRegex(ValueError, 'stale checkout'):
            evidence.validate(dict(report, commit=current['commit']), suite, baseline, current)
        first, *rest = baseline['inputs']
        for changed in (rest, [first, first, *rest], [dict(first, sha256='0' * 64), *rest],
                        [dict(first, modified=not first['modified']), *rest],
                        [dict(first, source_url='changed'), *rest]):
            with self.assertRaisesRegex(ValueError, 'changed measurement inputs'):
                evidence.validate(report, suite, baseline, dict(current, inputs=changed))

    def test_frozen_snapshot_requires_identical_bytes(self):
        suite = site.read_snapshot('re')['re']
        baseline = site.validated_capture(suite)
        current = dict(baseline, commit=site.git('rev-parse', 'HEAD'))
        self.assertTrue(evidence.same_frozen_inputs(suite, baseline, current))
        inputs = baseline['inputs']
        for changed in (inputs[1:], inputs + [inputs[0]],
                        [dict(inputs[0], sha256='0' * 64), *inputs[1:]]):
            self.assertFalse(evidence.same_frozen_inputs(suite, baseline, dict(current, inputs=changed)))

    def test_python_archive_requires_git_proof_of_android_only_change(self):
        # Real published revisions immediately before and after the host compiler change.
        def snapshot(revision):
            data = (site.git('show', f'{revision}:Makefile') + '\n').encode()
            row = dict(path='Makefile', tracked=True, modified=False, sha256=hashlib.sha256(data).hexdigest())
            return dict(commit=revision, inputs=[row]), data

        before, original = snapshot('06f676db4d2a4d90fc27bb06529cb56a18e31081')
        after, updated = snapshot('9bbcdc2b93b16248daa921d4c221210003943d89')
        self.assertNotEqual(original, updated)
        self.assertTrue(evidence.archived_python_makefile(before, after))
        for snapshot in (before, after):
            row, = snapshot['inputs']
            for change in (dict(sha256='0' * 64), dict(tracked=False), dict(modified=True)):
                invalid = dict(snapshot, inputs=[row | change])
                self.assertFalse(evidence.archived_python_makefile(invalid, after))
                self.assertFalse(evidence.archived_python_makefile(before, invalid))
        for altered in (updated.replace(b'CLI_COMPILER_INPUTS', b'OTHER_INPUTS'),
                        updated.replace(b'ANDROID_PROFILE_CC = ', b'CC = '),
                        updated.replace(b'profile.c', b'other.c'),
                        updated + b'\nCC = $(ANDROID_PROFILE_CC)\n'):
            self.assertNotEqual(evidence.python_build_rules(original), evidence.python_build_rules(altered))

    def test_script_archive_verifies_frozen_css_and_window_prerequisites(self):
        def snapshot(revision):
            rows = []
            for path in ('Makefile', 'src/ui/css/color.c', 'src/ui/scene3d_color.c',
                         'src/platform/x11/clipboard.h', 'tests/coverage/freeze.ts', 'scripts/site_coverage.py',
                         'tools/native-env', 'tools/runner/register.c'):
                data = (site.git('show', revision + ':' + path) + '\n').encode()
                rows.append(dict(path=path, tracked=True, modified=False, sha256=hashlib.sha256(data).hexdigest()))
            return dict(suite='typescript', commit=revision, inputs=rows)
        baseline = snapshot('a91036a159d06915cef3095516949af42749891d')
        current = snapshot('d9840f0f7226a5eb65d8e7165c39a088d3949b1d')
        keys = ('compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers',
                'zx-html.so', 'zx-modules.so', 'web_worker', 'web_module', 'web_wasm')
        def verified():
            digest = hashlib.sha256(json.dumps(baseline, separators=(',', ':')).encode()).hexdigest()
            measurement = dict(capture=baseline, capture_sha256=digest, imports_stable=True, artifacts_stable=True,
                               validated_before_and_after_freeze=True, artifacts={key: 'c' * 64 for key in keys})
            return evidence.archived_toolchain(dict(name='typescript', measurement=measurement), baseline, current)
        self.assertTrue(verified())
        self.assertTrue(evidence.native_source_matches(current['commit'], current['inputs'][3]))
        for snapshot in (baseline, current):
            for row in snapshot['inputs'][:3]:
                for key, value in [('tracked', False), ('modified', True), ('sha256', '0' * 64)]:
                    old, row[key] = row[key], value
                    self.assertFalse(verified(), row['path'])
                    row[key] = old
        data = (site.git('show', current['commit'] + ':Makefile') + '\n').encode()
        for suffix in (b'CC = false\n', b'HDRS += $(shell false)\n', b'\tHDRS += modules/new/name.h\n',
                       b'ZX_HTML_SRCS += $(HDRS)\n', b'ZX_HEADERS += modules/new/name.h\n'):
            self.assertNotEqual(evidence.script_build_rules(data), evidence.script_build_rules(data + suffix))

    def test_language_archive_keeps_web_inputs_and_proves_harness(self):
        revision = site.git('rev-parse', 'HEAD')
        paths = ['tests/coverage/freeze.ts', 'scripts/site_coverage.py']
        inputs = [dict(path=p, sha256=hashlib.sha256((site.git('show', f'{revision}:{p}') + '\n').encode()).hexdigest())
                  for p in paths]
        inputs.extend(dict(path=p, sha256='0' * 64) for p in
                      ['src/compiler/codegen/link.c', 'src/compiler/frontends/c99/include/math.h',
                       'tests/coverage/typescript/suite.ts', 'modules/text/html/document.c', 'tools/web/reader.c'])
        capture = dict(suite='typescript', commit=revision, inputs=inputs)
        keys = {'compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers',
                'web_worker', 'web_module', 'web_wasm'}
        inputs.append(dict(path='tests/coverage/web-engine.ts', sha256='0' * 64))
        measurement = dict(capture=capture, imports_stable=True, artifacts_stable=True,
                           validated_before_and_after_freeze=True, artifacts={key: '0' * 64 for key in keys})
        suite = dict(name='typescript', measurement=measurement)
        def sign():
            measurement['capture_sha256'] = hashlib.sha256(json.dumps(capture, separators=(',', ':')).encode()).hexdigest()
        sign()
        current = dict(capture, inputs=[dict(item) for item in inputs])
        current['inputs'][2]['sha256'] = '1' * 64
        self.assertTrue(evidence.archived_toolchain(suite, capture, current))
        self.assertFalse(evidence.same_frozen_inputs(suite, capture, current))
        for item in inputs[3:] + inputs[:2]:
            old = item['sha256']
            item['sha256'] = '2' * 64
            sign()
            self.assertFalse(evidence.archived_toolchain(suite, capture, current), item['path'])
            item['sha256'] = old

    def test_ui_archive_only_allows_frozen_compiler_changes(self):
        revision = site.git('rev-parse', 'HEAD')
        harness = ['tests/coverage/freeze.ts', 'tests/coverage/run.ts', 'scripts/site_coverage.py']
        for name in ('cui', 'html', 'love', 'mui', 'x-charts'):
            paths = [*harness, 'src/ui/html/dom.c', 'src/zx/execute.c', 'src/platform/web/execution.ts',
                     'src/compiler/frontends/c99/include/math.h', f'tests/coverage/{name}/cases.ts',
                     'modules/text/html/document.c', 'src/compiler/frontends/java/parser.c']
            def digest(path):
                source = site.git('show', revision + ':' + path) + '\n'
                return hashlib.sha256(source.encode()).hexdigest()
            inputs = [dict(path=path, sha256=digest(path) if path in harness else 'a' * 64) for path in paths]
            captured = dict(suite=name, commit=revision, inputs=inputs)
            keys = ['compiler', 'reference']
            if name == 'html':
                keys.extend(['runner', 'zx-html.so', 'zx-modules.so', 'input_probe', 'markup_probe'])
            digest = hashlib.sha256(json.dumps(captured, separators=(',', ':')).encode()).hexdigest()
            measurement = dict(capture=captured, capture_sha256=digest, imports_stable=True, artifacts_stable=True,
                               validated_before_and_after_freeze=True, artifacts={k: 'b' * 64 for k in keys})
            suite = dict(name=name, measurement=measurement)
            live = dict(captured, inputs=[dict(row) for row in inputs])
            live['inputs'][-1]['sha256'] = 'c' * 64
            self.assertTrue(evidence.archived_toolchain(suite, captured, live))
            self.assertFalse(evidence.same_frozen_inputs(suite, captured, live))
            for row in live['inputs'][:-1]:
                prior = row['sha256']
                row['sha256'] = 'd' * 64
                self.assertFalse(evidence.archived_toolchain(suite, captured, live), row['path'])
                row['sha256'] = prior
            del measurement['artifacts'][keys[-1]]
            with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
                evidence.archived_toolchain(suite, captured, live)

    def test_native_source_matches_the_sdk_runner_and_specification_pins(self):
        old = '10e69f0e034c5a737f87ad96b3e28f5f01d5e380'
        new = 'f9df92b924b9d5bfaccd4b888f0595ca2c35aa1b'
        wire = dict(path='src/zx/wire.h', tracked=True, modified=False,
                    sha256='c5f0a9e4f80575f12d40f1962d647796cdb5eb4968957dce009c532319eb2fdc')
        runner = dict(path='src/zx/apps.c', tracked=True, modified=False,
                      sha256='d30e79f0afbe5f04dda27a69b91457b9fbcb9e54d1a72fd35f72027f9788e9e8')
        self.assertTrue(evidence.native_source_matches(old, wire))
        self.assertFalse(evidence.native_source_matches(new, wire))
        self.assertTrue(evidence.native_source_matches(new, runner))
        for row in (wire, runner):
            for change in (dict(modified=True), dict(tracked=False), dict(sha256='0' * 64),
                           dict(path='src/zx/../wire.h'), dict(path='src/zx/execute.c')):
                self.assertFalse(evidence.native_source_matches(old, row | change))

    def test_typescript_archive_requires_pinned_dom_and_runtime_sources(self):
        self.check_script_archive('typescript')

    def test_javascript_archive_requires_pinned_dom_and_runtime_sources(self):
        self.check_script_archive('javascript')

    def check_script_archive(self, language):
        def snapshot(rev):
            paths = ['tests/coverage/freeze.ts', 'scripts/site_coverage.py', 'tools/native-env',
                     'tools/runner/register.c', 'src/ui/html/dom.c', 'src/zx/execute.c']
            rows = []
            for path in paths:
                source = (site.git('show', rev + ':' + path) + '\n').encode()
                if path == 'src/zx/execute.c':
                    pin = site.git('rev-parse', rev + ':zx-runtime')
                    source = (site.git('-C', 'zx-runtime', 'show', pin + ':' + path) + '\n').encode()
                rows.append(dict(path=path, tracked=True, modified=False, sha256=hashlib.sha256(source).hexdigest()))
            return dict(suite=language, commit=rev, inputs=rows)

        baseline = snapshot('ad564450fe68d74283503962243e603fc3be9b32')
        current = snapshot('cfe12ed38cac83b3bc6bcd0e0fd674a16ce3d997')
        artifacts = {name: 'a' * 64 for name in ('compiler', 'runner', 'worker', 'native_runtime', 'native_headers',
                     'reference', 'zx-html.so', 'zx-modules.so', 'web_worker', 'web_module', 'web_wasm')}
        if language == 'javascript':
            artifacts['engine262'] = 'b' * 64

        def verified():
            digest = hashlib.sha256(json.dumps(baseline, separators=(',', ':')).encode()).hexdigest()
            measurement = dict(capture=baseline, capture_sha256=digest, imports_stable=True, artifacts_stable=True,
                               validated_before_and_after_freeze=True, artifacts=artifacts)
            return evidence.archived_toolchain(dict(name=language, measurement=measurement, results=[]), baseline, current)

        self.assertTrue(verified())
        for index in (-2, -1):
            self.assertNotEqual(baseline['inputs'][index], current['inputs'][index])
            for snap in (baseline, current):
                row = snap['inputs'][index]
                for change in (dict(sha256='0' * 64), dict(modified=True), dict(tracked=False)):
                    snap['inputs'][index] = row | change
                    self.assertFalse(verified())
                snap['inputs'][index] = row
        del artifacts['zx-html.so']
        with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
            verified()

    def test_javascript_driver_only_accepts_unrelated_suite_bodies(self):
        def snapshot(revision):
            path = 'tests/coverage/run.ts'
            source = (site.git('show', revision + ':' + path) + '\n').encode()
            row = dict(path=path, tracked=True, modified=False, sha256=hashlib.sha256(source).hexdigest())
            return dict(commit=revision, inputs=[row])

        old = snapshot('65420f17db1c6bd3e4b1ef1c6d0060674cff6ae2')
        new = snapshot('8178af6d21e985858a1aef5486cb31d57dfa3d17')
        self.assertNotEqual(old['inputs'], new['inputs'])
        self.assertTrue(evidence.javascript_driver_matches(old, new))
        self.assertFalse(evidence.javascript_driver_matches(snapshot(site.git('rev-parse', old['commit'] + '^')), new))
        for snap in old, new:
            item, = snap['inputs']
            for change in (dict(sha256='0' * 64), dict(modified=True), dict(tracked=False)):
                self.assertFalse(evidence.javascript_driver_matches(snap, dict(snap, inputs=[item | change])))

    def test_javascript_archive_proves_private_header_tree(self):
        def snapshot(revision, *extra):
            rows = []
            for path in ('tests/coverage/freeze.ts', 'scripts/site_coverage.py', 'tools/runner/register.c',
                         'src/bundle_format.h', *extra):
                source = (site.git('show', revision + ':' + path) + '\n').encode()
                rows.append(dict(path=path, tracked=True, modified=False, sha256=hashlib.sha256(source).hexdigest()))
            return dict(suite='javascript', commit=revision, inputs=rows)

        baseline = snapshot('40681e2776cb6607e95c5d47b9245f7772792ba9')
        current = snapshot('4c07972ba206fb14d98b1fec0c8b09a7f3a8e6fb', 'src/ui/html/dom_origin.h')
        self.assertNotEqual(baseline['inputs'][3], current['inputs'][3])
        keys = ('compiler', 'runner', 'worker', 'reference', 'engine262', 'native_runtime',
                'zx-html.so', 'zx-modules.so', 'web_worker', 'web_module', 'web_wasm')
        artifacts = {key: 'c' * 64 for key in keys}
        artifacts['native_headers'] = evidence.javascript_header_digest(baseline)

        def verified():
            digest = hashlib.sha256(json.dumps(baseline, separators=(',', ':')).encode()).hexdigest()
            measurement = dict(capture=baseline, capture_sha256=digest, imports_stable=True, artifacts_stable=True,
                               validated_before_and_after_freeze=True, artifacts=artifacts)
            suite = dict(name='javascript', measurement=measurement, results=[])
            return evidence.archived_toolchain(suite, baseline, current)

        self.assertTrue(verified())
        for row in baseline['inputs'][3:] + current['inputs'][3:]:
            for key, value in [('tracked', False), ('modified', True), ('sha256', '0' * 64)]:
                old, row[key] = row[key], value
                self.assertFalse(verified(), row['path'])
                row[key] = old
        current['inputs'].append(snapshot(current['commit'], 'src/ui/html/dom_window.h')['inputs'][-1])
        self.assertFalse(verified())
        current['inputs'].pop()
        artifacts['native_headers'] = '0' * 64
        self.assertFalse(verified())

    def test_javascript_archive_checks_frozen_dependency_blobs(self):
        def capture(revision):
            pin = site.git('rev-parse', revision + ':modules/bytes')
            data = (site.git('-C', 'modules/bytes', 'show', pin + ':zx-package.json') + '\n').encode()
            row = dict(path='modules/bytes/zx-package.json', modified=False, tracked=True,
                       sha256=hashlib.sha256(data).hexdigest(),
                       source_url=f'https://git.waozi.xyz/ziran/bytes/src/commit/{pin}/zx-package.json')
            inputs = [row]
            for repo, source in [('modules/javascript', 'parents.c'),
                                 ('src/compiler', 'frontends/c99/include/math.h')]:
                commit = site.git('rev-parse', revision + ':' + repo)
                data = (site.git('-C', repo, 'show', commit + ':' + source) + '\n').encode()
                inputs.append(dict(path=repo + '/' + source, sha256=hashlib.sha256(data).hexdigest()))
            for path in ('tests/coverage/freeze.ts', 'scripts/site_coverage.py', 'tools/runner/register.c'):
                data = (site.git('show', revision + ':' + path) + '\n').encode()
                inputs.append(dict(path=path, sha256=hashlib.sha256(data).hexdigest()))
            return dict(suite='javascript', commit=revision, inputs=inputs)

        baseline = capture('8c99c79c5aee897d47c23aa116c9eec07da3dd55')
        current = capture('dc65502f53537e1ed2b30c010ee5cd236573c2fa')
        self.assertNotEqual(baseline['inputs'][0]['sha256'], current['inputs'][0]['sha256'])
        artifacts = {key: 'a' * 64 for key in ('compiler', 'runner', 'worker', 'reference', 'engine262',
                     'zx-html.so', 'zx-modules.so', 'web_worker', 'web_module', 'web_wasm',
                     'native_runtime', 'native_headers')}

        def digest(obj):
            return hashlib.sha256(json.dumps(obj, separators=(',', ':')).encode()).hexdigest()

        def verify(import_hash=None):
            measurement = dict(capture=baseline, capture_sha256=digest(baseline), imports_stable=True,
                               frozen_imports_sha256=import_hash or digest(baseline['inputs'][:3]),
                               artifacts_stable=True, validated_before_and_after_freeze=True, artifacts=artifacts)
            suite = dict(name='javascript', measurement=measurement, results=[])
            return evidence.archived_toolchain(suite, baseline, current)

        self.assertTrue(verify())
        with self.assertRaisesRegex(ValueError, 'Frozen SDK import digest mismatch'):
            verify('0' * 64)
        for snapshot in (baseline, current):
            row = snapshot['inputs'][0]
            for change in (dict(sha256='f' * 64), dict(tracked=False), dict(modified=True), dict(source_url='')):
                snapshot['inputs'][0] = row | change
                self.assertFalse(verify())
            snapshot['inputs'][0] = row
        for path in ('modules/javascript/temporal.c', 'modules/bytes/../zx-package.json',
                     'tests/coverage/javascript/run.ts'):
            self.assertFalse(evidence.javascript_dependency_matches(current['commit'], row | dict(path=path)))
        current['inputs'].pop(0)
        self.assertFalse(verify())

    def test_javascript_archive_proves_sources_edited_after_the_run(self):
        old = '40681e2776cb6607e95c5d47b9245f7772792ba9'
        new = site.git('rev-parse', 'HEAD')
        edited = ['Makefile', 'package.json', 'tests/coverage/README.md', 'tests/coverage/javascript/progress.ts']
        runner = 'zx-runner/desktop.mk'

        def snapshot(revision, extra=()):
            rows = []
            for path in ('tests/coverage/freeze.ts', 'scripts/site_coverage.py', 'tools/runner/register.c',
                         *edited, runner, *extra):
                if path == runner:
                    pin = site.git('rev-parse', revision + ':zx-runner')
                    data = subprocess.check_output(['git', 'show', pin + ':desktop.mk'], cwd=site.ROOT / 'zx-runner')
                else:
                    data = subprocess.check_output(['git', 'show', revision + ':' + path], cwd=site.ROOT)
                rows.append(dict(path=path, tracked=path != runner, modified=path == runner,
                                 sha256=hashlib.sha256(data).hexdigest()))
            return dict(suite='javascript', commit=revision, inputs=rows)

        baseline, current = snapshot(old), snapshot(new)
        # The SDK links this file to the pinned runner.
        linked = 'src/zx/ui/timers.c'
        pin = site.git('rev-parse', old + ':zx-runner')
        data = subprocess.check_output(['git', 'show', pin + ':' + linked], cwd=site.ROOT / 'zx-runner')
        row = dict(path=linked, tracked=True, modified=False, sha256=hashlib.sha256(data).hexdigest())
        self.assertTrue(evidence.javascript_source_matches(old, row))
        for change in (dict(sha256='0' * 64), dict(modified=True), dict(path='src/../' + linked)):
            self.assertFalse(evidence.javascript_source_matches(old, row | change))
        artifacts = {key: 'c' * 64 for key in (
            'compiler', 'runner', 'worker', 'reference', 'engine262', 'native_runtime', 'native_headers',
            'zx-html.so', 'zx-modules.so', 'web_worker', 'web_module', 'web_wasm')}

        def verified():
            digest = hashlib.sha256(json.dumps(baseline, separators=(',', ':')).encode()).hexdigest()
            measurement = dict(capture=baseline, capture_sha256=digest, imports_stable=True, artifacts_stable=True,
                               validated_before_and_after_freeze=True, artifacts=artifacts)
            suite = dict(name='javascript', measurement=measurement, results=[])
            with patch.object(site, 'validated_capture', return_value=baseline):
                return evidence.archived_toolchain(suite, baseline, current)

        for path in edited:
            before, after = ([row['sha256'] for row in snap['inputs'] if row['path'] == path]
                             for snap in (baseline, current))
            self.assertNotEqual(before, after, path)
        self.assertFalse(verified())  # The API worker was not frozen
        artifacts['api_worker'] = 'd' * 64
        self.assertTrue(verified())
        for row in baseline['inputs'][3:]:
            changes = [('sha256', '0' * 64)]
            if row['path'] != runner:
                changes += [('tracked', False), ('modified', True)]
            for key, value in changes:
                previous, row[key] = row[key], value
                self.assertFalse(verified(), (row['path'], key))
                row[key] = previous
        # A new file is unrelated. One the measured revision had was omitted.
        current['inputs'].append(dict(path='tests/coverage/javascript/new-probe.ts', sha256='1' * 64))
        self.assertTrue(verified())
        # So is a new import from a package the run used, but only in that version.
        shared = dict(path='node_modules/core-js/internals/a.js', sha256='2' * 64)
        current['inputs'] += [shared, dict(path='node_modules/core-js/modules/b.js', sha256='3' * 64)]
        self.assertFalse(verified())
        baseline['inputs'].append(dict(shared))
        self.assertTrue(verified())
        shared['sha256'] = '4' * 64
        self.assertFalse(verified())
        shared['sha256'] = '2' * 64
        current['inputs'][-1]['path'] = 'tests/coverage/javascript/cases.ts'
        self.assertFalse(verified())
        for path in ('node_modules/playwright-core/index.js', 'src/ui/css/color.c'):
            current['inputs'][-1]['path'] = path
            self.assertFalse(verified(), path)

    def test_archived_python_launcher_requires_exact_historical_hash(self):
        revision = site.git('rev-parse', 'HEAD')
        paths = ['tests/coverage/freeze.ts', 'scripts/site_coverage.py', 'ziran',
                 'tests/zx-image/web_browser.mjs', 'tests/coverage/python/cases.ts', 'tests/coverage/web-engine.ts']
        inputs = [dict(path=p, sha256=hashlib.sha256((site.git('show', f'{revision}:{p}') + '\n').encode()).hexdigest())
                  for p in paths]
        capture = dict(suite='python', commit=revision, inputs=inputs)
        keys = {'compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers',
                'zx-http.so', 'web_worker', 'web_module', 'web_wasm'}
        measurement = dict(capture=capture, imports_stable=True, artifacts_stable=True,
                           validated_before_and_after_freeze=True, artifacts={key: '0' * 64 for key in keys})
        suite = dict(name='python', measurement=measurement, results=[dict(feature='builtin.input')])

        def sign():
            measurement['capture_sha256'] = hashlib.sha256(json.dumps(capture, separators=(',', ':')).encode()).hexdigest()

        sign()
        current = dict(capture, inputs=[dict(item) for item in inputs])
        current['inputs'][2]['sha256'] = '1' * 64
        self.assertTrue(evidence.archived_toolchain(suite, capture, current))
        self.assertFalse(evidence.same_frozen_inputs(suite, capture, current))
        for item in inputs[2:]:
            old = item['sha256']
            item['sha256'] = '2' * 64
            sign()
            self.assertFalse(evidence.archived_toolchain(suite, capture, current), item['path'])
            item['sha256'] = old

    def test_archive_keeps_case_and_module_checks(self):
        suite = site.read_snapshot('ip')['ip']
        baseline = site.validated_capture(suite)
        current = dict(baseline, commit=site.git('rev-parse', 'HEAD'))
        self.assertTrue(evidence.archived_toolchain(suite, baseline, current))
        for prefix in ('modules/ip/', 'tests/coverage/ip/'):
            inputs = [row for row in current['inputs'] if not row['path'].startswith(prefix)]
            self.assertFalse(evidence.archived_toolchain(suite, baseline, dict(current, inputs=inputs)))
        suite['measurement']['artifacts_stable'] = False
        with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
            evidence.archived_toolchain(suite, baseline, current)

    def test_matching_captures_require_stable_imports(self):
        for name in ('javascript', 'typescript'):
            if name == 'javascript':
                suite, inventory = self.archived_javascript()
            else:
                suite = site.read_snapshot(name)[name]
            measurement = suite['measurement']
            capture = measurement['capture']
            report = dict(format=1, commit=capture['commit'],
                          generated_at=datetime.now(timezone.utc).isoformat())
            measurement['imports_stable'] = True
            if name == 'javascript':
                with patch.object(evidence, 'score_inventory', return_value=inventory):
                    evidence.validate(report, suite, capture, capture)
            else:
                evidence.validate(report, suite, capture, capture)
            for flag in (False, None):
                if flag is None:
                    del measurement['imports_stable']
                else:
                    measurement['imports_stable'] = flag
                with self.subTest(name=name, flag=flag), self.assertRaisesRegex(ValueError, 'stable imports'):
                    evidence.validate(report, suite, capture, capture)

    def test_changed_input_and_artifact(self):
        snapshot = site.read_snapshot('java')
        suite = snapshot['java']
        baseline = suite['measurement']['capture']
        measured = snapshot['measurements']['java']
        report = dict(format=1, commit=baseline['commit'], generated_at=measured['generated_at'])
        with self.assertRaisesRegex(ValueError, 'changed measurement inputs'):
            evidence.validate(report, suite, baseline, dict(baseline, inputs=baseline['inputs'][1:]))
        measured['freeze']['artifacts'].pop('compiler')
        with self.assertRaisesRegex(ValueError, 'Inconsistent frozen evidence'):
            evidence.provenance(suite, measured)

    def test_lua_measurement_inputs(self):
        capture = site.capture('lua')
        paths = {row['path'] for row in capture['inputs']}
        required = {'modules/lua/base.c', 'modules/lua/table.c', 'modules/lua/bit.c',
                    'tests/coverage/lua/extensions.ts', 'tests/coverage/lua/luajit.py',
                    'tests/coverage/lua/measurement.ts', 'zx-runner/desktop.mk',
                    'zx-runtime/portable.mk', 'src/zx/ui/timers.c'}
        self.assertFalse(required - paths)

    def test_javascript_provider_capture(self):
        capture = site.capture('javascript')
        paths = {item['path'] for item in capture['inputs']}
        self.assertFalse(any('..' in path.split('/') for path in paths))
        required = {'zx-runner/desktop.mk', 'zx-runtime/portable.mk', 'src/ui/html/provider.c',
                    'src/ui/html/dom.c', 'src/ui/html/dom_viewport.h', 'tests/coverage/native.ts',
                    'modules/javascript/temporal.c', 'tests/coverage/portable.ts', 'tests/coverage/javascript/cases.ts',
                    'tools/runner/register.c', 'modules/time/clock-host.c', 'modules/host/clib.c'}
        self.assertFalse(required - paths)
        artifacts = ('compiler', 'runner', 'worker', 'reference', 'engine262', 'native_runtime',
                     'native_headers', 'library_worker', 'zx-html.so', 'zx-modules.so', 'web_worker', 'web_module',
                     'web_wasm', 'image_reader', 'api_worker')
        data = json.dumps(capture, separators=(',', ':'), ensure_ascii=False).encode()
        measurement = dict(capture=capture, capture_sha256=hashlib.sha256(data).hexdigest(),
                           validated_before_and_after_freeze=True, artifacts_stable=True,
                           artifacts={name: '0' * 64 for name in artifacts})
        suite = dict(name='javascript', measurement=measurement, results=[])
        with self.assertRaisesRegex(ValueError, 'import digest'):
            site.validated_capture(suite)
        imports = [row for row in capture['inputs'] if row['path'].startswith(
            ('modules/', 'src/compiler/frontends/c99/include/'))]
        encoded = json.dumps(imports, separators=(',', ':'), ensure_ascii=False).encode()
        measurement['frozen_imports_sha256'] = hashlib.sha256(encoded).hexdigest()
        self.assertEqual(site.validated_capture(suite), capture)
        for key in ('zx-html.so', 'zx-modules.so', 'library_worker', 'image_reader', 'api_worker'):
            value = measurement['artifacts'].pop(key)
            with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
                site.validated_capture(suite)
            measurement['artifacts'][key] = value

    def test_script_archive_checks_standalone_core_link_rules(self):
        old = (site.git('show', '2bbb4806a1d0eea3d20cd1e5b57b2355d5b22177:Makefile') + '\n').encode()
        new = (site.git('show', 'd09b38b0baa90b66b63351ca97bc9d5a089f7331:Makefile') + '\n').encode()
        rules = evidence.script_build_rules
        self.assertNotEqual(old, new)
        self.assertIsNotNone(rules(old))
        self.assertEqual(rules(old), rules(new))
        for change in (new.replace(b'-static-pie', b'-static'), new + b'CFLAGS += $(ZX_CORE_LINK)\n',
                       new + b'ZX_RUN_FLAGS += -O0\n', new.replace(b'$(ZX_CORE_LINK)', b'$(LDFLAGS)')):
            self.assertNotEqual(rules(old), rules(change))

    def test_javascript_archive_proves_shared_build_publication(self):
        def snapshot(commit):
            source = (site.git('show', commit + ':Makefile') + '\n').encode()
            row = dict(path='Makefile', tracked=True, modified=False, sha256=hashlib.sha256(source).hexdigest())
            return dict(suite='javascript', commit=commit, inputs=[row])

        old = snapshot('8c99c79c5aee897d47c23aa116c9eec07da3dd55')
        for commit in ('dffedc9a54e83b50b120b5fc5032399f7237ff05', 'fb613452866760c4eb4fab928791fab750b43767'):
            new = snapshot(commit)
            self.assertTrue(evidence.archived_makefile(old, new, evidence.script_build_rules))
            self.assertFalse(evidence.archived_makefile(new, old, evidence.script_build_rules))
            self.assertFalse(evidence.archived_makefile(dict(old, suite='python'), new, evidence.script_build_rules))
            new['inputs'][0]['modified'] = True
            self.assertFalse(evidence.archived_makefile(old, new, evidence.script_build_rules))

    def test_script_archive_proves_dom_rebuild_dependency(self):
        compiler = 'a2946dcb99f72e5ffcc7777a3418db19f475f08a'
        def snapshot(commit, revision):
            make = (site.git('show', commit + ':Makefile') + '\n').encode()
            path = 'frontends/typescript/dom.inc'
            dom = (site.git('-C', 'src/compiler', 'show', revision + ':' + path) + '\n').encode()
            return dict(commit=commit, inputs=[dict(path='Makefile', tracked=True, modified=False,
                                                   sha256=hashlib.sha256(make).hexdigest()),
                                               dict(path='src/compiler/' + path, sha256=hashlib.sha256(dom).hexdigest())])
        baseline = snapshot('60df519847cae3a3ca702abbe497b7334dbc965c', compiler)
        sdk = '3d57224e5935fe3e0a7ab636222d4d1a85c2116d'
        current = snapshot(sdk, site.git('rev-parse', sdk + ':src/compiler'))
        self.assertFalse(evidence.archived_script_makefile(baseline, current, {}))
        pins = {'compiler': compiler}
        self.assertTrue(evidence.archived_script_makefile(baseline, current, pins))
        for snap in (baseline, current):
            for item in snap['inputs']:
                old, item['sha256'] = item['sha256'], '0' * 64
                self.assertFalse(evidence.archived_script_makefile(baseline, current, pins))
                item['sha256'] = old

    def test_script_archive_requires_complete_trees_for_added_headers(self):
        old = 'a2946dcb99f72e5ffcc7777a3418db19f475f08a'
        sdk = '3d57224e5935fe3e0a7ab636222d4d1a85c2116d'
        new = site.git('rev-parse', sdk + ':src/compiler')
        def headers(rev):
            paths = site.git('-C', 'src/compiler', 'ls-tree', '-r', '--name-only', rev, '--', 'frontends/c99/include/')
            return [dict(path='src/compiler/' + path, sha256='0' * 64) for path in paths.splitlines()]
        before = dict(inputs=headers(old))
        after = dict(commit=sdk, inputs=headers(new))
        entry = next(i for i in after['inputs'] if i['path'].endswith('/endian.h'))
        with self.assertRaisesRegex(ValueError, 'addition'):
            evidence.archive_added_files('compiler', before, after, old)
        source = site.git('-C', 'src/compiler', 'show', new + ':frontends/c99/include/endian.h') + '\n'
        entry['sha256'] = hashlib.sha256(source.encode()).hexdigest()
        reduced = evidence.archive_added_files('compiler', before, after, old)
        self.assertEqual(reduced['inputs'], before['inputs'])
        self.assertIn(entry, after['inputs'])
        with self.assertRaisesRegex(ValueError, 'inventory'):
            evidence.archive_added_files('compiler', dict(inputs=before['inputs'][1:]), after, old)
        with self.assertRaisesRegex(ValueError, 'inventory'):
            evidence.archive_added_files('compiler', before, dict(after, inputs=after['inputs'] + [
                dict(path='src/compiler/frontends/c99/include/extra.h', sha256='0' * 64)]), old)
        with self.assertRaisesRegex(ValueError, 'history'):
            evidence.archive_added_files('compiler', before, dict(after, inputs=after['inputs'][1:]), old)

    def test_java_freezes_reader_and_imported_helpers(self):
        def digest(value):
            return hashlib.sha256(json.dumps(value, separators=(',', ':')).encode()).hexdigest()
        keys = ('compiler', 'runner', 'worker', 'native_runtime', 'native_headers', 'reference')
        imports = [dict(path=file, sha256='1' * 64) for file in (
            'modules/time/gregorian.h', 'src/compiler/frontends/c99/include/math.h',
            'src/compiler/frontends/java/numeric.c', 'src/compiler/frontends/java/calendar.c',
            'src/compiler/frontends/java/archives.c')]
        capture = dict(suite='java', inputs=list(imports))
        measurement = dict(capture=capture, capture_sha256=digest(capture), artifacts_stable=True,
                           validated_before_and_after_freeze=True, artifacts=dict.fromkeys(keys, '2' * 64))
        suite = dict(name='java', measurement=measurement)
        self.assertEqual(site.validated_capture(suite), capture)  # Historical report
        capture['inputs'].append(dict(path='tools/web/reader.mjs', sha256='3' * 64))
        measurement['capture_sha256'] = digest(capture)
        with self.assertRaisesRegex(ValueError, 'frozen coverage measurement'):
            site.validated_capture(suite)
        measurement['artifacts']['image_reader'] = '4' * 64
        with self.assertRaisesRegex(ValueError, 'import digest'):
            site.validated_capture(suite)
        measurement['frozen_imports_sha256'] = digest(imports)
        self.assertEqual(site.validated_capture(suite), capture)
        del capture['inputs'][2]
        measurement['capture_sha256'] = digest(capture)
        with self.assertRaisesRegex(ValueError, 'Missing Java SDK imports'):
            site.validated_capture(suite)

    def test_frontend_capture_uses_both_pins_and_detects_local_changes(self):
        with TemporaryDirectory() as tmp, patch.object(site, 'ROOT', Path(tmp)), \
                patch.object(evidence, 'ROOT', Path(tmp)):
            root = Path(tmp)
            compiler = root / 'src/compiler'
            frontend = compiler / 'frontends/c99'
            header = frontend / 'include/math.h'
            header.parent.mkdir(parents=True)
            header.write_bytes(b'original')

            def git(repo, *args):
                return subprocess.check_output(['git', '-c', 'user.name=Waozi', '-c', 'user.email=waozi@proton.me',
                                                *args], cwd=repo, text=True).strip()

            def commit(repo):
                git(repo, 'add', '--no-warn-embedded-repo', '--all')
                git(repo, 'commit', '-qm', 'fixture')
                return git(repo, 'rev-parse', 'HEAD')

            for repo in (frontend, compiler, root):
                git(repo, 'init', '-q')
            origin = 'https://git.waozi.xyz/ziran/frontend-c99'
            git(frontend, 'remote', 'add', 'origin', origin + '.git')
            pin = commit(frontend)
            revision = commit(compiler)
            commit(root)
            path = header.relative_to(root).as_posix()
            row, = site.capture_inputs('c', [path])['inputs']
            self.assertEqual(row, dict(path=path, sha256=hashlib.sha256(b'original').hexdigest(),
                                       modified=False, tracked=True, source_url=f'{origin}/src/commit/{pin}/include/math.h'))
            header.write_bytes(b'changed')
            extra = header.with_name('new.h')
            extra.write_bytes(b'new')
            paths = [path, extra.relative_to(root).as_posix()]
            for moved in (False, True):
                if moved:
                    commit(frontend)
                    commit(compiler)
                dirty, new = site.capture_inputs('c', paths)['inputs']
                self.assertTrue(dirty['tracked'])
                self.assertFalse(new['tracked'])
                for item in (dirty, new):
                    self.assertTrue(item['modified'])
                    self.assertNotIn('source_url', item)
                files = evidence.pinned_files('src/compiler', revision, 'frontends/c99/include/')
                self.assertEqual(set(files), {path})
                self.assertEqual(evidence.pinned_files('src/compiler', revision, 'frontends/'), files)
                self.assertEqual(evidence.pinned_blob(files, path), b'original')

    def test_script_archive_checks_frozen_headers_against_published_revision(self):
        revision = site.git('-C', 'src/compiler', 'rev-parse', 'origin/master')
        path = 'frontends/c99/include/math.h'
        source = evidence.pinned_blob(evidence.pinned_files('src/compiler', revision, path), 'src/compiler/' + path)
        header = dict(path='src/compiler/' + path, sha256=hashlib.sha256(source).hexdigest())
        module = dict(path='modules/javascript/parents.c', sha256='c' * 64)
        inputs = [module, header]
        artifacts = ('compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers')
        for language in ('typescript', 'javascript'):
            capture = dict(suite=language, commit=site.git('rev-parse', 'HEAD'), inputs=inputs)
            keys = list(artifacts)
            if language == 'javascript':
                keys.extend(['engine262', 'zx-html.so', 'web_worker', 'web_module', 'web_wasm'])
            measurement = dict(capture=capture, validated_before_and_after_freeze=True, artifacts_stable=True,
                               artifacts={name: '0' * 64 for name in keys})
            suite = dict(name=language, measurement=measurement, results=[])
            def sign():
                for key, data in [('capture_sha256', capture), ('frozen_imports_sha256', inputs)]:
                    measurement[key] = hashlib.sha256(json.dumps(data, separators=(',', ':')).encode()).hexdigest()
            sign()
            current = dict(capture, inputs=[module, dict(header, sha256='1' * 64)])
            pins = {'compiler': revision}
            self.assertEqual(evidence.historical_runtimes(suite, current, pins), {header['path']: header['sha256']})
            with self.assertRaisesRegex(ValueError, 'runtime selection'):
                evidence.historical_runtimes(suite, current, {'lua': revision})
            with self.assertRaisesRegex(ValueError, 'inventory'):
                evidence.historical_runtimes(suite, dict(current, inputs=[module]), pins)
            measurement['frozen_imports_sha256'] = '0' * 64
            with self.assertRaisesRegex(ValueError, 'import digest'):
                evidence.historical_runtimes(suite, current, pins)
            inputs[1] = dict(header, sha256='2' * 64)
            sign()
            with self.assertRaisesRegex(ValueError, 'revision mismatch'):
                evidence.historical_runtimes(suite, current, pins)
            inputs[1] = header

    def test_material_inputs_keep_shared_react_and_separate_native(self):
        native = {'modules/react/native.c', 'modules/react/native.d.ts',
                  'modules/react/native_touch.h'}
        shared = {'modules/react/index.c', 'modules/react/dom.c', 'modules/react/later.h',
                  'modules/react/zx-package.json', 'modules/ui/components.h'}
        for name in ('mui', 'x-charts', 'react-native'):
            with self.subTest(name=name):
                paths = {item['path'] for item in site.capture(name)['inputs']}
                self.assertFalse(shared - paths)
                self.assertEqual(native & paths, native if name == 'react-native' else set())

    def test_html_and_react_capture_shared_parser(self):
        for name in ('cui', 'html', 'love', 'mui', 'react', 'x-charts'):
            with self.subTest(name=name):
                paths = {item['path'] for item in site.capture(name)['inputs']}
                required = {'modules/text/html/document.c', 'modules/text/html/reflected_strings.h'}
                self.assertFalse(required - paths)
                if name == 'x-charts':
                    required = {'modules/charts/chart.c', 'tests/coverage/components/browser.ts',
                                'tests/coverage/freeze.ts', 'node_modules/@mui/x-charts/index.mjs'}
                    self.assertFalse(required - paths)
                if name == 'mui':
                    self.assertIn('node_modules/@mui/material/index.mjs', paths)
                if name in ('cui', 'love', 'mui', 'x-charts'):
                    required = {'tests/coverage/freeze.ts', 'src/ui/html/attributes.c',
                                'src/ui/html/document.h', 'src/ui/html/tokenizer.c',
                                'modules/json/host.c', 'tools/web/natives.ts'}
                    self.assertFalse(required - paths)
                    self.assertNotIn('src/ui/html/dom.c', paths)
                if name == 'html':
                    self.assertIn('src/ui/html/dom.c', paths)
                else:
                    self.assertIn('node_modules/playwright-core/browsers.json', paths)
                    self.assertTrue(any(p.startswith('node_modules/playwright-core/lib/') for p in paths))

    def test_raylib_window_provider_inputs(self):
        paths = {item['path'] for item in site.capture('raylib')['inputs']}
        required = {'modules/host/window.c', 'modules/host/x11_device.h', 'src/platform/x11/gpu.c',
                    'src/platform/x11/gpu.h', 'src/platform/x11/present.h'}
        self.assertFalse(required - paths)

    def test_typescript_browser_and_provider_inputs(self):
        paths = {item['path'] for item in site.capture('typescript')['inputs']}
        required = {'tests/coverage/console.ts', 'tests/coverage/web-engine.ts',
                    'tools/native-env', 'src/ui/html/provider.c', 'modules/text/html/reflection.c',
                    'modules/text/html/internal.h', 'node_modules/playwright-core/package.json',
                    'node_modules/playwright-core/index.js', 'node_modules/playwright-core/browsers.json'}
        self.assertFalse(required - paths)
        self.assertTrue(any(p.startswith('node_modules/playwright-core/lib/') for p in paths))

    def test_python_input_engine_evidence(self):
        capture = site.capture('python')
        paths = {item['path'] for item in capture['inputs']}
        self.assertTrue({'tests/coverage/web-engine.ts', 'tests/zx-image/web_browser.mjs'} <= paths)
        encoded = json.dumps(capture, separators=(',', ':'), ensure_ascii=False).encode()
        base = {'compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers',
                'zx-http.so', 'zx-modules.so', 'zx-html.so'}
        measurement = dict(capture=capture, capture_sha256=hashlib.sha256(encoded).hexdigest(),
                           validated_before_and_after_freeze=True, artifacts_stable=True,
                           artifacts={key: '0' * 64 for key in base})
        suite = dict(name='python', measurement=measurement, results=[dict(feature='builtin.print')])
        self.assertTrue({'modules/process/command-host.c', 'modules/process/command-web.ts',
                         'tests/coverage/python/providers.c'} <= paths)
        for key in ('python_host', 'zx-process.so'):
            with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
                site.validated_capture(suite)
            measurement['artifacts'][key] = '1' * 64
        self.assertEqual(site.validated_capture(suite), capture)
        suite['results'].append(dict(feature='builtin.input'))
        for key in ('web_worker', 'web_module', 'web_wasm'):
            with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
                site.validated_capture(suite)
            measurement['artifacts'][key] = '1' * 64
        self.assertEqual(site.validated_capture(suite), capture)

        # A filtered run can use stdin without targeting builtin.input.
        suite['results'] = [dict(id='site_notices.py-builtin.license', feature='builtin.license')]
        self.assertEqual(site.validated_capture(suite), capture)
        for key in ('web_worker', 'web_module', 'web_wasm'):
            digest = measurement['artifacts'].pop(key)
            with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
                site.validated_capture(suite)
            measurement['artifacts'][key] = digest
        suite['results'] = [dict(id='site_paths.py-stdlib.site', feature='stdlib.site')]
        with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
            site.validated_capture(suite)
        for key in ('web_worker', 'web_module', 'web_wasm'):
            del measurement['artifacts'][key]
        self.assertEqual(site.validated_capture(suite), capture)

    def test_python_input_header_is_bound_to_capture(self):
        results = [dict(id='case.py-builtin.license', feature='builtin.license')]
        path = 'tests/coverage/python/programs/case.py'
        with TemporaryDirectory() as directory, patch.object(site, 'ROOT', Path(directory)):
            program = site.ROOT / path
            program.parent.mkdir(parents=True)
            for value, needed in [('', False), ('q\n', True), (' ', True)]:
                program.write_text('# Covers: builtin.license\n# Stdin: ' + json.dumps(value) + '\nlicense()\n')
                inputs = [dict(path=path, sha256=hashlib.sha256(program.read_bytes()).hexdigest())]
                self.assertEqual(site.python_uses_input_engine(results, inputs), needed)
            program.write_text('license()\n')
            with self.assertRaisesRegex(ValueError, 'differs from frozen'):
                site.python_uses_input_engine(results, inputs)
            with self.assertRaisesRegex(ValueError, 'Missing captured'):
                site.python_uses_input_engine(results, [])

    def test_typescript_frozen_artifacts(self):
        base = {'compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers'}
        web = {'web_worker', 'web_module', 'web_wasm'}
        # Retain the earlier formats for measurements taken before each addition.
        for sources, artifacts in [([], base), (['tests/coverage/web-engine.ts'], base | web),
                                   (['tests/coverage/web-engine.ts', 'tools/native-env'],
                                    base | web | {'zx-html.so'}),
                                   (['tests/coverage/web-engine.ts', 'tools/native-env', 'tools/runner/register.c'],
                                    base | web | {'zx-html.so', 'zx-modules.so'})]:
            capture = dict(suite='typescript', inputs=[dict(path=p, sha256='0' * 64)
                           for p in ['tests/coverage/run.ts', *sources]])
            data = json.dumps(capture, separators=(',', ':')).encode()
            measurement = dict(capture=capture, capture_sha256=hashlib.sha256(data).hexdigest(),
                               validated_before_and_after_freeze=True, artifacts_stable=True,
                               artifacts={name: '0' * 64 for name in artifacts})
            suite = dict(name='typescript', measurement=measurement)
            self.assertEqual(site.validated_capture(suite), capture)
            invalid = [artifacts - {name} for name in artifacts] + [artifacts | {'extra'}]
            if sources:
                invalid.append(artifacts - web)
            for keys in invalid:
                measurement['artifacts'] = {name: '0' * 64 for name in keys}
                with self.subTest(sources=sources, keys=keys), self.assertRaisesRegex(ValueError, 'Invalid frozen'):
                    site.validated_capture(suite)

    def test_c_frozen_artifact_contract(self):
        capture = dict(suite='c', commit='a' * 40,
                       inputs=[dict(path='tests/coverage/c/run.ts', sha256='0' * 64)])
        measurement = dict(capture=capture,
                           capture_sha256=hashlib.sha256(json.dumps(capture, separators=(',', ':')).encode()).hexdigest(),
                           validated_before_and_after_freeze=True, artifacts_stable=True,
                           artifacts={name: '0' * 64 for name in
                                      ('compiler', 'runner', 'worker', 'reference', 'native_runtime', 'native_headers')})
        suite = dict(name='c', measurement=measurement)
        self.assertEqual(site.validated_capture(suite), capture)
        measurement['artifacts'].pop('worker')
        with self.assertRaisesRegex(ValueError, 'Invalid frozen'):
            site.validated_capture(suite)

    def test_capture_skips_local_task_metadata(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            for name in ('src/compiler/.kanban/done/task.txt', 'src/compiler/parser.h',
                         'src/compiler/.config', 'src/compiler/kanban.c'):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            self.assertEqual(set(site.directory_inputs(root, 'src')),
                             {'src/compiler/parser.h', 'src/compiler/.config', 'src/compiler/kanban.c'})

    def test_go_capture_follows_compiler_and_shared_codecs(self):
        paths = {item['path'] for item in site.capture('go-stdlib')['inputs']}
        self.assertTrue({'src/compiler/frontends/go/parser.c', 'src/compiler/frontends/go/hex_calls.h',
                         'src/compiler/frontends/go/hex_helpers.h', 'src/compiler/frontends/c99/include/ziran_value.h',
                         'src/ui/html/document.c', 'modules/text/html/document.c', 'modules/bytes/bytes.c',
                         'modules/bytes/ziran_bytes.h', 'modules/javascript/operators.c',
                         'tests/coverage/go-stdlib/programs/hex.go', 'tests/coverage/grammar.ts'} <= paths)
        self.assertTrue({'src/compiler/frontends/go/native/gen.go', 'src/compiler/frontends/python/tests/main.py',
                         'src/compiler/frontends/go/tests/bytes.go', 'src/ui/html/dom.c'}.isdisjoint(paths))

    def test_c_capture_includes_frozen_runner_inputs(self):
        paths = {item['path'] for item in site.capture('c')['inputs']}
        self.assertNotIn('src/compiler/frontends/pascalscript/tests/check.py', paths)
        self.assertNotIn('src/compiler/frontends/pascalscript/package.py', paths)
        self.assertTrue({'tests/coverage/freeze.ts', 'tests/coverage/native.ts',
                         'src/compiler/tools/sources.list', 'src/compiler/frontends/go/parser.c',
                         'tests/coverage/python/providers.c', 'modules/process/command-host.c',
                         'tests/coverage/portable.ts', 'tests/coverage/c/run.ts',
                         'src/compiler/frontends/c99/include/ziran_value.h'} <= paths)

    def test_c_live_report_is_not_frozen_evidence(self):
        capture = dict(suite='c', commit='a' * 40,
                       inputs=[dict(path='tests/coverage/c/run.ts', sha256='0' * 64)])
        report = dict(format=1, commit=capture['commit'],
                      generated_at=datetime.now(timezone.utc).isoformat())
        with self.assertRaisesRegex(ValueError, 'missing frozen artifacts'):
            evidence.validate(report, dict(name='c'), capture, capture)

    def test_partial_publication(self):
        with self.assertRaisesRegex(ValueError, 'Incomplete coverage'):
            evidence.validate_publication(dict(suites=[]))


if __name__ == '__main__':
    unittest.main()
