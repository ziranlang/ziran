#!/usr/bin/env python3
"""Check that the example audit never promotes incomplete evidence to a pass."""
import copy
from pathlib import Path
import subprocess
import tempfile
import unittest

import image_parity as audit


class EvidenceChecks(unittest.TestCase):
    def setUp(self):
        self.sources = ['examples/sample/main.ts', 'examples/sample/main.lua']
        self.groups = {'examples/sample': self.sources}
        self.rows = [dict(group='examples/sample', source=source, status='measured',
                          revision='current', bytes=172, sha256='same', modules=[],
                          non_function_bytes=172, imports=[]) for source in self.sources]

    def failures(self, rows, required=()):
        summary = audit.summarize(self.groups, rows, 'current')
        return audit.verification_failures(summary, 'current', required)

    def test_complete_identical_images_pass(self):
        self.assertEqual(self.failures(self.rows, self.groups), [])

    def test_missing_variant_fails(self):
        self.assertEqual(self.failures(self.rows[:1]), ['examples/sample'])

    def test_single_entry_build_is_not_a_cross_language_equality(self):
        summary = audit.summarize({'examples/sample': self.sources[:1]}, self.rows[:1], 'current')
        group = summary['comparisons'][0]
        self.assertTrue(group['verified'])
        self.assertFalse(group['comparable'])
        self.assertNotIn('byte_identical', group)
        self.assertEqual(audit.verification_failures(summary, 'current', []), [])
        self.assertEqual(audit.verification_failures(summary, 'current', self.groups),
                         ['examples/sample'])

    def test_inventory_keeps_single_entries_and_public_launchers(self):
        with tempfile.TemporaryDirectory(prefix='parity-discovery-') as directory:
            root = Path(directory)
            files = {'examples/windows-app/main.tsx': '',
                     'examples/two-counters/ziran.toml': '[app]\nsource="host.tsx"\n',
                     'examples/two-counters/host.tsx': '',
                     'examples/raylib/py.tsx': '', 'examples/raylib/sample.py': '',
                     'examples/gdx/Catch.java': '', 'examples/gdx/java.bindings': '',
                     'examples/frameworks/love.lua': '',
                     'examples/frameworks/orbit.c': '',
                     'examples/windows-app/modules/pkg/main.lua': ''}
            for name, content in files.items():
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content)
            groups = audit.discover(root)
            self.assertEqual(groups['examples/windows-app'], ['examples/windows-app/main.tsx'])
            self.assertEqual(groups['examples/raylib'], ['examples/raylib/py.tsx'])
            self.assertIn('examples/two-counters/host', groups)
            self.assertIn('examples/gdx/console', groups)
            self.assertEqual(sum(map(len, groups.values())), 5)

    def test_build_and_reader_failures_cannot_pass(self):
        for status in ('dependency-unprepared', 'compile-error', 'compile-timeout',
                       'verify-error', 'inspect-error', 'revision-changed-retry', 'revision-unsealed'):
            with self.subTest(status=status):
                rows = copy.deepcopy(self.rows)
                rows[1]['status'] = status
                self.assertEqual(self.failures(rows), ['examples/sample'])

    def test_later_edits_preserve_earlier_sealed_groups(self):
        with tempfile.TemporaryDirectory(prefix='parity-sealing-') as directory:
            out = Path(directory)
            (out / 'rows').mkdir()
            rows = {row['source']: dict(row) for row in self.rows}
            later = dict(self.rows[0], group='examples/later', source='examples/later/main.ts')
            rows[later['source']] = later
            self.assertTrue(audit.seal_group(rows, 'examples/sample',
                                            {'id': 'current'}, {'id': 'current'}, out))
            self.assertFalse(audit.seal_group(rows, 'examples/later',
                                             {'id': 'current'}, {'id': 'changed'}, out))
            self.assertEqual(rows[self.sources[0]]['status'], 'measured')
            self.assertEqual(rows[later['source']]['status'], 'revision-changed-retry')

    def test_mixed_or_stale_revisions_fail(self):
        for versions in (('current', 'old'), ('old', 'old')):
            with self.subTest(versions=versions):
                rows = copy.deepcopy(self.rows)
                for row, version in zip(rows, versions):
                    row['revision'] = version
                self.assertEqual(self.failures(rows), ['examples/sample'])

    def test_equal_size_is_not_equal_bytes(self):
        self.rows[1]['sha256'] = 'different'
        self.assertEqual(self.failures(self.rows, self.groups), ['examples/sample'])
        self.assertEqual(self.failures(self.rows), [])
        result = audit.summarize(self.groups, self.rows, 'current')['comparisons'][0]
        self.assertFalse(result['byte_identical'])
        self.assertEqual(result['semantic_equivalence'], 'not-established')

    def test_missing_cache_is_distinct_from_missing_source(self):
        cache = Path('/audit/cache')
        self.assertEqual(audit.compile_status(
            'cannot resolve source package ziran/rpc at /audit/cache/ziran/projects/x/packages/y/ziran/rpc',
            cache), 'dependency-unprepared')
        self.assertEqual(audit.compile_status(
            'cannot resolve source package ziran/rpc at /project/modules/rpc', cache),
            'compile-error')
        self.assertEqual(audit.compile_status('parse failure', cache), 'compile-error')
        self.assertEqual(audit.compile_status('timeout: compiler', cache), 'compile-timeout')

    def test_staged_edits_change_snapshot(self):
        with tempfile.TemporaryDirectory(prefix='parity-evidence-') as directory:
            root = Path(directory)
            def git(*args):
                return subprocess.run(['git', '-C', str(root), *args], check=True,
                                      capture_output=True)
            git('init', '-q')
            (root / 'src/compiler').mkdir(parents=True)
            (root / 'build').mkdir()
            (root / 'build/ziran-compile').write_bytes(b'fixture binary')
            checker = root / 'spec/zx-spec/build/zx01-check'
            checker.parent.mkdir(parents=True)
            checker.write_bytes(b'fixture reader')
            source = root / 'input.c'
            source.write_text('before\n')
            git('add', '.')
            git('-c', 'user.name=Fixture', '-c', 'user.email=fixture@example.invalid',
                'commit', '-qm', 'fixture')
            before = audit.snapshot(root)
            source.write_text('after\n')
            git('add', 'input.c')
            after = audit.snapshot(root)
            self.assertNotEqual(before['id'], after['id'])
            self.assertEqual(before['sdk'], after['sdk'])

            # Newly added frontend entries must invalidate an inventory even
            # before another session stages them.
            example = root / 'examples/sample'
            example.mkdir(parents=True)
            (example / 'main.ts').write_text('export function main() {}\n')
            (example / 'main.lua').write_text('return 42\n')
            added = audit.snapshot(root)
            self.assertNotEqual(after['id'], added['id'])
            (example / 'main.lua').write_text('return 43\n')
            self.assertNotEqual(added['id'], audit.snapshot(root)['id'])

            # Imported helpers and assets are inputs even before Git tracks
            # them, and even when their names are not discovered entry names.
            for helper in (example / 'helper.lua', root / 'modules/pkg/data.bin'):
                helper.parent.mkdir(parents=True, exist_ok=True)
                helper.write_bytes(b'before')
                first = audit.snapshot(root)
                helper.write_bytes(b'after')
                self.assertNotEqual(first['id'], audit.snapshot(root)['id'])


if __name__ == '__main__':
    unittest.main()
