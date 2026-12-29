#!/usr/bin/env python3
"""Guard authoritative references and prevent implementation credit leaking into standards."""
import gzip
import json
from pathlib import Path
import re
import tempfile
import unittest
import zipfile

import formats
import office
import spreadsheet
import spreadsheet_model


class FormatScope(unittest.TestCase):
    def test_spreadsheet_mutations_target_the_named_fields(self):
        from lxml import etree as ET
        import spreadsheet_variants
        for name in ('ods', 'xlsx'):
            previous = None
            for source, member, index, attr, field, _, keys in spreadsheet_model.cases(name):
                strict = keys[0].startswith('ecma1.')
                if (source, member, strict) != previous:
                    parts = spreadsheet_variants.parts_for(source, strict)
                    nodes = list(ET.fromstring(parts[member]).iter())
                    previous = source, member, strict
                node = nodes[index]
                if attr:
                    self.assertIn(attr, node.attrib, (source, member, index))
                self.assertEqual(ET.QName(attr or node.tag).localname, field, (source, member, index))

    def test_group_boundary(self):
        groups = formats.site.GROUPS
        self.assertEqual(groups['formats'][1], ('json', 'xml', 'yaml', 'csv', 'tsv', 'struct', *office.SPREADSHEETS))
        for name in office.OFFICE:
            self.assertIn(name, formats.site.REPORTS)
            self.assertEqual(sum(name in members for _, members in groups.values()), 1)
        self.assertNotIn('workbook', formats.site.SUITES)
        self.assertNotIn('workbook', formats.site.REPORTS)
        self.assertNotIn('implementation-formats', groups)
        for _, names in groups.values():
            self.assertNotIn('workbook', names)

    def test_compression_missing_and_failing_checks(self):
        rows = formats.fixtures('compression')
        suite, _ = formats.report('compression', rows, [])
        self.assertEqual(suite['summary']['untested_features'], len(rows))
        self.assertFalse(suite['summary']['inventory_complete'])
        failure = dict(id=rows[0]['id'], feature=rows[0]['id'], status='fail')
        suite, _ = formats.report('compression', rows, [failure])
        self.assertEqual(suite['summary']['failed'], 1)
        self.assertEqual(suite['summary']['untested_features'], len(rows) - 1)
        self.assertFalse(suite['summary']['inventory_complete'])
        self.assertFalse(suite['summary']['requirement_inventory_complete'])

    def test_compression_snapshot(self):
        site = formats.site
        data = site.read_snapshot('compression')
        suite = data['compression']
        site.validation.expand_inventory(suite)
        self.assertEqual(set(suite['categories']), {'DEFLATE', 'ZLIB', 'GZIP', 'LZ4 block format'})
        self.assertFalse(suite['summary']['requirement_inventory_complete'])
        self.assertEqual(site.examples_link('compression'), '/core/zip')
        index = (site.SITE / 'coverage.html').read_text()
        for category in ('DEFLATE', 'ZLIB', 'GZIP', 'LZ4+block+format'):
            self.assertIn(f'href="/coverage/compression?category={category}&amp;state=all#compression-features"', index)
        self.assertIn('/coverage/compression</loc>', (site.SITE / 'sitemap.xml').read_text())
        paths = {item['path'] for item in data['measurements']['compression']['inputs']}
        self.assertTrue({'modules/zip/codecs.c', 'modules/zip/deflate.c'} <= paths)

    def test_generated_navigation(self):
        site = formats.site.SITE
        self.assertFalse((site / 'coverage/workbook.html').exists())
        for page in [site / 'coverage.html', site / 'sitemap.xml', *(site / 'coverage').glob('*.html')]:
            with page.open() as stream:
                for line in stream:
                    if '/coverage/workbook' in line or 'implementation-formats' in line:
                        self.fail(f'Stale Workbook target in {page.name}')

    def test_published_format_digests_use_wrapping_markup(self):
        for name in (*office.OFFICE, 'commonmark', 'gfm', 'compression', 'yaml'):
            page = (formats.site.SITE / 'coverage' / f'{name}.html').read_text()
            measured = formats.site.read_snapshot(name)['measurements'][name]
            # Formatting may wrap the label separately from the code element.
            pattern = r'Frozen ([^<>]+?) SHA-256 <code\s*>([0-9a-f]{64})</code\s*>'
            pairs = re.findall(pattern, ' '.join(page.split()))
            self.assertCountEqual(pairs, measured['artifacts'].items(), name)

    def test_authoritative_format_references(self):
        for name, url in [('csv', formats.RFC), ('tsv', formats.TSV)]:
            suite, _ = formats.report(name, formats.fixtures(name), [])
            self.assertEqual(formats.site.inventory_reference(name, suite)[1], url)
            self.assertTrue(all(row['url'] == url for row in suite['features']))
            self.assertFalse(suite['summary']['inventory_complete'])
            self.assertEqual(suite['summary']['passed'], 0)

    def test_published_spreadsheet_evidence(self):
        for name in office.SPREADSHEETS:
            snapshot = formats.site.read_snapshot(name)
            suite = snapshot[name]
            formats.site.validation.expand_inventory(suite)
            measured = snapshot['measurements'][name]
            self.assertFalse(suite['summary']['requirement_inventory_complete'])
            backends = {spreadsheet.BACKEND}
            if name == 'gnumeric':
                import gnumeric_fragments
                site = formats.site
                site.validation.validate_scores(suite)
                backends.add('c99/native')
                fragments = {r['feature'] for r in suite['results'] if r['backends'] == {'c99/native': 'pass'}}
                self.assertEqual(fragments, gnumeric_fragments.wanted())
                self.assertEqual(len({measured['artifacts'][key] for key in fragments}), 418)
                self.assertIn('gnumeric-fragment-reader', measured['artifacts'])
            if name in ('ods', 'xlsx'):
                backends.update((spreadsheet.PORTABLE, spreadsheet_model.BACKEND))
                formats.site.validation.validate_scores(suite)
                backends.add('c99/native')
                structural = [r for r in suite['results'] if 'c99/native' in r['backends']]
                self.assertTrue(suite['summary']['inventory_complete'])
                self.assertEqual(suite['summary']['untested_features'], 0)
                self.assertTrue(structural)
                if name == 'ods':
                    self.assertTrue(any('manifest-schema.rng' in r['feature'] for r in structural))
                else:
                    self.assertIn('xlsx-fragment-reader', measured['artifacts'])
                    import spreadsheet_fragments
                    fragments = {r['feature'] for r in structural if r['detail'].startswith('XLSX XML fragment')}
                    self.assertEqual(fragments, spreadsheet_fragments.remaining())
                    self.assertEqual(len(fragments), len({measured['artifacts'][key] for key in fragments}))
                for row in structural:
                    self.assertIn(row['feature'], measured['artifacts'])
                    self.assertEqual(row['backends'], {'c99/native': 'pass'})
                model = {key for *_, keys in spreadsheet_model.cases(name) for key in keys}
                cases = {row['feature']: row for row in suite['results']}
                for row in spreadsheet.schema_rows(name):
                    backend = spreadsheet_model.BACKEND if row['id'] in model else spreadsheet.PORTABLE
                    self.assertEqual(set(cases[row['id']]['backends']), {backend})
                    self.assertIn(row['id'], measured['artifacts'])
                for key in office.IMPORT:
                    if name == 'xlsx':
                        self.assertIn('Portable reopen of Excel export', cases['import-' + key]['detail'])
                    self.assertEqual(set(cases['import-' + key]['backends']),
                                     {spreadsheet.BACKEND, spreadsheet.PORTABLE})
            self.assertEqual(set(suite['summary']['backends']), backends)
            self.assertEqual(suite['categories']['Import']['tested'], len(office.IMPORT))
            self.assertIn('libspreadsheet', measured['artifacts'])
            self.assertEqual(suite['sources'][0], office.SOURCES[office.OFFICE[name][0]])
            self.assertEqual({row['id']: row['url'] for row in suite['features'] if row['category'] in ('Import', 'Export')},
                             {row['id']: row['url'] for row in office.inventory(name)})
            self.assertIn('output', measured['artifacts'])
            self.assertEqual(suite['categories']['Export']['untested'], 0)

    def test_tsv_quotes_and_invalid_width(self):
        rows = {r['id']: r for r in formats.fixtures('tsv')}
        self.assertEqual(rows['literal-quotes']['expected'][1][1], '"hello"')
        self.assertEqual(rows['quoted-tab-is-not-escape']['operation'], 'reject')
        self.assertEqual(rows['unequal-field-count']['expected'], 'reject')
        dialect = json.loads((formats.HERE / 'tsv-dialect.json').read_text())
        self.assertEqual(len(dialect), 6)
        self.assertNotIn('quoted-tab', rows)

    def test_csv_api_choices_do_not_score(self):
        ids = {r['id'] for r in formats.fixtures('csv')}
        self.assertFalse(ids & {'parse-no-records', 'generate-no-records',
                                'reject-zero-fields', 'empty-field-roundtrip'})
        self.assertTrue({'quoted-cr', 'quoted-lf', 'quoted-crlf', 'doubled-quote'} <= ids)

    def test_yaml_observations(self):
        import yaml_cases
        self.assertFalse(yaml_cases.matches({'items': [True]}, {'items': [1]}))
        self.assertTrue(yaml_cases.matches({'value': 1500}, {'value': 1500.0}))
        rows = formats.fixtures('yaml')
        failure = dict(id=rows[0]['id'], feature=rows[0]['id'], status='fail', backends={'typescript/zx': 'fail'})
        suite, _ = formats.report('yaml', rows, [failure])
        self.assertEqual(suite['summary']['failed'], 1)
        self.assertEqual(suite['summary']['untested_features'], len(rows) - 1)
        self.assertFalse(suite['summary']['inventory_complete'])
        snapshot = formats.site.read_snapshot('yaml')['yaml']
        formats.site.validation.validate_scores(snapshot)
        self.assertEqual(snapshot['summary']['passed'], len(rows))
        self.assertFalse(snapshot['summary']['requirement_inventory_complete'])

    def test_tabular_profiles(self):
        for name, size in [('csv', 49), ('tsv', 16), ('gnumeric', 23), ('ods', 24), ('xlsx', 22)]:
            with self.subTest(name=name):
                rows = formats.fixtures(name)
                suite, _ = formats.report(name, rows, [])
                self.assertEqual(len({row['id'] for row in rows}), size)
                self.assertEqual(list(suite['categories'])[:2], ['Import', 'Export'])
                if name in formats.DELIMITED:
                    self.assertEqual(suite['summary']['untested_features'], size)
                else:
                    self.assertGreater(suite['summary']['untested_features'], size)
                self.assertEqual(suite['summary']['untested_features'], len(suite['features']))
                self.assertFalse(suite['summary']['requirement_inventory_complete'])
                self.assertEqual(formats.site.inventory_reference(name, suite)[1], office.reference(name))
                self.assertEqual(suite['sources'][:-1], [office.SOURCES[key] for key in office.OFFICE[name]])
                if name in office.SPREADSHEETS:
                    self.assertEqual(office.input_digest(name), json.loads(spreadsheet.PIN.read_text())[name])
                    self.assertEqual(suite['categories']['Import']['total'], 11)
                    for row in suite['features']:
                        if row['category'] not in ('Import', 'Export'):
                            self.assertEqual(row['status'], 'untested')
                            continue
                        section, link = office.clause(name, row['id'].split('-', 1)[1])
                        self.assertIn(section, row['name'])
                        self.assertEqual(row['url'], link)

    def test_unmeasured_export_has_no_cases(self):
        rows = formats.fixtures('xlsx')
        results = spreadsheet.compare(rows, {'import': office.IMPORT})
        suite, _ = formats.report('xlsx', rows, results)
        self.assertEqual(suite['summary']['cases'], 11)
        self.assertEqual(suite['categories']['Export']['untested'], 11)
        self.assertFalse(any(row['cases'] for row in suite['features'] if row['category'] == 'Export'))
        with self.assertRaises(KeyError):
            spreadsheet.compare(rows, {'import': {}})
        rejected = spreadsheet.compare(rows, {'import': None})
        self.assertEqual([r['status'] for r in rejected], ['fail'] * 11)

    def test_export_readers_detect_changes(self):
        with tempfile.TemporaryDirectory() as scratch:
            for name, reader in [('gnumeric', spreadsheet.gnumeric), ('ods', spreadsheet.ods),
                                 ('xlsx', spreadsheet.xlsx)]:
                path = Path(scratch) / name
                office.pack(name, path)
                rows = formats.fixtures(name)

                def failures():
                    results = spreadsheet.compare(rows, {'export': reader(path)})
                    self.assertEqual(len(results), len(rows) - 11)
                    return {r['id'] for r in results if r['status'] == 'fail'}

                self.assertEqual(failures(), set())
                if name == 'gnumeric':
                    xml = gzip.decompress(path.read_bytes()).replace(b'ValueType="20"', b'ValueType="60"')
                    path.write_bytes(gzip.compress(xml.replace(b'Bold="1"', b'Bold="0"')))
                    self.assertEqual(failures(), {'export-boolean', 'export-bold'})
                else:
                    with zipfile.ZipFile(path) as source:
                        parts = {key: source.read(key) for key in source.namelist()}
                    with zipfile.ZipFile(path, 'w', compression=zipfile.ZIP_DEFLATED) as dest:
                        for key, data in parts.items():
                            if name == 'xlsx':
                                data = data.replace(b'<f>B1*2</f>', b'<f>B1*3</f>').replace(b'<b/>', b'<b val="0"/>')
                            else:
                                data = data.replace(b'[.B1]*2', b'[.B1]*3')
                            dest.writestr(key, data)
                    extra = 'export-bold' if name == 'xlsx' else 'export-mimetype'
                    self.assertEqual(failures(), {extra, 'export-formula'})

    def test_original_evidence_preserved(self):
        archive = json.loads((Path(__file__).parent / 'evidence/format-scope-before-20261216.json').read_text())
        for name, count in [('csv', 29), ('tsv', 6), ('workbook', 7)]:
            snapshot = archive['snapshots'][name]
            self.assertEqual(len(snapshot[name]['features']), count)
            self.assertIn(name, snapshot['measurements'])


if __name__ == '__main__':
    unittest.main()
