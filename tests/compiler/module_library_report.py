#!/usr/bin/env python3
"""Focused example reports preserve history without inventing missing evidence."""
import contextlib
import importlib.util
import io
import json
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'examples/module-libraries'))
spec = importlib.util.spec_from_file_location('library_report', ROOT / 'examples/module-libraries/report.py')
report = importlib.util.module_from_spec(spec)
spec.loader.exec_module(report)
LANGS = ('python', 'ts', 'js', 'lua', 'c99', 'java')


class FocusedReport(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.here = self.root / 'suite'
        self.here.mkdir()
        (self.here / 'specs_sample.py').write_text('')
        (self.root / 'adapter.c').write_text('adapter input')
        (self.root / 'modules').mkdir()
        self.operations = {name: [('m.answer()', 42)] for name in ('old', 'new', 'pending')}
        entries = []
        for name in self.operations:
            (self.root / 'modules' / (name + '.c')).write_text(name)
            entries.append(dict(module=name, source=name + '.c', package='ziran/test', entry=name))
        self.history = [dict(module='old', language=lang, status='failed' if lang == 'c99' else 'passed')
                        for lang in LANGS]
        self.previous = dict(verified_at='historical full run', modules=self.history)
        (self.here / 'verification.json').write_text(json.dumps(self.previous))
        self.rows = []
        for lang in LANGS:
            source = 'new.' + lang
            (self.root / source).write_text('example source')
            self.rows.append(dict(module='new', language=lang, status='passed', source=source,
                                  source_sha256=report.digest(self.root / source),
                                  module_sha256=report.digest(self.root / 'modules/new.c'),
                                  inputs={'adapter.c': report.digest(self.root / 'adapter.c')}))
        self.fake = SimpleNamespace(ROOT=self.root, HERE=self.here, LANGS=LANGS,
                                    inventory=lambda: entries,
                                    specs=lambda group: self.operations,
                                    spec_modules=lambda: [SimpleNamespace(CASES=self.operations)])

    def run_report(self, rows, focused=True):
        evidence = self.root / 'results.json'
        evidence.write_text(json.dumps(rows))
        argv = ['report.py', str(evidence)] + (['--module', 'new'] if focused else [])
        with patch.object(report, 'examples', self.fake), patch.object(sys, 'argv', argv), contextlib.redirect_stdout(io.StringIO()):
            report.main()

    def test_complete_focused_update_preserves_history_and_marks_pending(self):
        self.run_report(self.rows)
        result = json.loads((self.here / 'verification.json').read_text())
        self.assertCountEqual([row for row in result['modules'] if row['module'] == 'old'], self.history)
        self.assertEqual(result['verified_at'], self.previous['verified_at'])
        self.assertEqual(result['pending_evidence'], ['pending'])
        self.assertEqual(len(result['modules']), 12)
        self.assertIn('| `ziran/test:pending` | [pending.c](../../modules/pending.c) | U | U | U | U | U | U |',
                      (self.here / 'MATRIX.md').read_text())

    def test_focused_update_requires_every_frontend(self):
        with self.assertRaisesRegex(SystemExit, 'Require exactly'):
            self.run_report(self.rows[:-1])
        self.assertEqual(json.loads((self.here / 'verification.json').read_text()), self.previous)

    def test_full_report_still_requires_all_entries(self):
        with self.assertRaisesRegex(SystemExit, 'Require exactly'):
            self.run_report(self.rows + self.history, focused=False)

    def test_focused_update_still_rejects_changed_inputs(self):
        (self.root / 'adapter.c').write_text('changed after verification')
        with self.assertRaisesRegex(SystemExit, 'Input changed after verification'):
            self.run_report(self.rows)


if __name__ == '__main__':
    unittest.main()
