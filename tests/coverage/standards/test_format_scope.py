#!/usr/bin/env python3
"""Guard authoritative references and prevent implementation credit leaking into standards."""
import json
from pathlib import Path
import unittest

import formats


class FormatScope(unittest.TestCase):
    def test_group_boundary(self):
        groups = formats.site.GROUPS
        self.assertIn('tsv', groups['formats'][1])
        self.assertNotIn('workbook', groups['formats'][1])
        self.assertIn('workbook', groups['implementation-formats'][1])

    def test_authoritative_format_references(self):
        for name, url in [('csv', formats.RFC), ('tsv', formats.TSV)]:
            suite, _ = formats.report(name, formats.fixtures(name), [])
            self.assertEqual(formats.site.inventory_reference(name, suite)[1], url)
            self.assertTrue(all(row['url'] == url for row in suite['features']))
            self.assertFalse(suite['summary']['inventory_complete'])
            self.assertEqual(suite['summary']['passed'], 0)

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

    def test_original_evidence_preserved(self):
        archive = json.loads((Path(__file__).parent / 'evidence/format-scope-before-20261216.json').read_text())
        for name, count in [('csv', 29), ('tsv', 6), ('workbook', 7)]:
            snapshot = archive['snapshots'][name]
            self.assertEqual(len(snapshot[name]['features']), count)
            self.assertIn(name, snapshot['measurements'])


if __name__ == '__main__':
    unittest.main()
