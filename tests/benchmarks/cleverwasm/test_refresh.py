"""Remeasure target selection on the source capture's errored rows.

Pure unit tests on the --indices validation and the receipt's inline-verdict
classification; no compiler, SDK build, network or benchmark corpus is used.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import os
import sys
import struct
import unittest

from build import check_image, runner_recipe
from compare import ARCHIVE, ASSET, PAGE_SHA256, ZX01, compare, compare_page, scope_check, summarize
from refresh import (HARNESS, ROOT, TRANSITION, adapter_transition, record_source,
                     assemble, copy_captured_folder, digest, main, manifest,
                     proven_inlined, read, remeasure_targets, save, selection,
                     verified_rows, verify_manifest, verify_toolchains)

ERRORED = [10, 11, 32, 60, 64, 65]


class PageTest(unittest.TestCase):
    def test_archived_pairs_and_raw_identity(self):
        raw = ARCHIVE.read_bytes()
        page = compare_page(raw)
        self.assertEqual(page['format'], 'ZX04')
        self.assertEqual(page['baseline'], PAGE_SHA256)
        self.assertEqual(page['total']['matched'], 152)
        self.assertEqual(page['total']['clever_wins'], 152)
        self.assertAlmostEqual(page['total']['zx_over_clever'], 219.17678507054018)
        with self.assertRaisesRegex(ValueError, 'pinned'):
            compare_page(raw + b' ')
        with self.assertRaisesRegex(ValueError, 'verified ZX01'):
            compare_page(raw, read(ARCHIVE))
        with self.assertRaisesRegex(ValueError, 'verified ZX01'):
            compare(read(ZX01), read(ARCHIVE), baseline=digest(ZX01))

    def test_current_page(self):
        current = read(ROOT / ASSET)
        result = compare_page(ARCHIVE.read_bytes(), current)
        self.assertEqual(result['total']['matched'], current['matched'])
        self.assertEqual(current['attempted'], 162)

    def test_only_common_pairs_contribute(self):
        before = dict(common=dict(zx=2, clever=3), lost=dict(zx=3, clever=1), gained=None)
        after = dict(common=dict(zx=1, clever=6), lost=None, gained=dict(zx=5, clever=1))
        rows = {'lost': dict(build={'error': 'timeout'}, zx=[], clever=[])}
        result = summarize(before, after, rows, 'test', 'baseline', 2)
        self.assertEqual(result['lost'], ['lost'])
        self.assertEqual(result['gained'], ['gained'])
        self.assertEqual(result['current_over_original'], {'common': {'zx': 0.5, 'clever': 2}})
        self.assertEqual(result['failures'], {'zx: timeout': 1})


class AdapterTransitionTest(unittest.TestCase):
    def test_only_reviewed_inputs(self):
        with TemporaryDirectory() as folder:
            work = Path(folder)
            (work / 'previous-fixed.json').symlink_to(ARCHIVE)
            (work / 'previous-expanded.json').symlink_to(HARNESS.parent / 'suites/cleverwasm-expanded.json')
            harness = {name: digest(HARNESS / name) for name in TRANSITION if name.endswith(('.py', '.h'))}
            revision = dict(harness=harness, wasm2c=TRANSITION['wasm2c'])
            self.assertIn('DataView', adapter_transition(work, revision))
            for name in harness:
                with self.assertRaisesRegex(ValueError, name):
                    adapter_transition(work, dict(revision, harness={**harness, name: 'changed'}))
            with self.assertRaisesRegex(ValueError, 'wasm2c'):
                adapter_transition(work, dict(revision, wasm2c='changed'))
            for name in ['previous-expanded.json', 'previous-fixed.json']:
                (work / name).unlink()
                (work / name).write_text('{}')
                with self.assertRaisesRegex(ValueError, name):
                    adapter_transition(work, revision)

    def test_source_identity_and_explicit_provenance(self):
        with TemporaryDirectory() as folder:
            source = Path(folder) / 'bench.c'
            source.write_text('int i;')
            previous = [{'build': {'source_sha256': digest(source)}}] * 2
            build = {}
            record_source(source.parent, build, previous)
            self.assertNotIn('adapter_change', build)
            earlier = build['source_sha256']
            source.write_text('int j;')
            with self.assertRaisesRegex(ValueError, 'Guest adapter changed'):
                record_source(source.parent, {}, previous)
            record_source(source.parent, build, previous, adapter_change='reviewed update')
            self.assertEqual(build['adapter_change'], {'from': [earlier], 'to': digest(source),
                                                       'reason': 'reviewed update'})


class HostRecipeTest(unittest.TestCase):
    command = ('set -e; trap cleanup EXIT; python3 tools/compiler-cache.py "cache path" "$output" cc \\\n'
               '  -O2 -DZX_DIRECT_CLIB -- modules/host/clib.c src/zx/main.c src/zx/launch.c '
               '--link -s -lm -ldl -pthread; chmod u+x "$output"')

    def test_cli_flags_and_sources(self):
        self.assertEqual(runner_recipe('mkdir -p build\n' + self.command),
                         dict(compiler='cc', flags='-O2 -DZX_DIRECT_CLIB',
                              sources='modules/host/clib.c src/zx/main.c src/zx/launch.c',
                              link='-s -lm -ldl -pthread'))

    def test_reject_drift(self):
        for plan in ['', self.command + '\n' + self.command, self.command.replace('--link', ''),
                     self.command.replace('main.c', 'other.c'),
                     self.command.replace('src/zx/launch.c', 'src/zx/main.c')]:
            with self.assertRaises(ValueError):
                runner_recipe(plan)


class ImageHeaderTest(unittest.TestCase):
    def test_current_header_only(self):
        with TemporaryDirectory() as folder:
            image = Path(folder) / 'bench.zx'
            for revision in (1, 2):
                for features in (7, 23, 39, 55):
                    image.write_bytes(struct.pack('<4sIII', b'ZX01', revision, 16, features))
                    self.assertEqual(check_image(image), 16)
            for revision, size, features in [(1, 16, 0), (2, 16, 15), (2, 16, 6),
                                             (2, 16, 71), (3, 16, 7), (2, 17, 7)]:
                image.write_bytes(struct.pack('<4sIII', b'ZX01', revision, size, features))
                with self.assertRaises(ValueError):
                    check_image(image)
            image.write_bytes(b'ZX01')
            with self.assertRaisesRegex(ValueError, 'Truncated'):
                check_image(image)


class SelectionTest(unittest.TestCase):
    def test_subset_selection(self):
        self.assertEqual(remeasure_targets([32, 10, 11], ERRORED), [10, 11, 32])

    def test_whole_error_set_still_allowed(self):
        self.assertEqual(remeasure_targets(ERRORED, ERRORED), sorted(ERRORED))

    def test_passing_index_rejected(self):
        with self.assertRaisesRegex(ValueError, 'not among the errored rows '
                                    r'\(10,11,32,60,64,65\): 61'):
            remeasure_targets([10, 11, 32, 61], ERRORED)

    def test_duplicate_indices_rejected(self):
        with self.assertRaisesRegex(ValueError, 'Duplicate indices'):
            remeasure_targets([10, 10, 32], ERRORED)

    def test_empty_selection_rejected(self):
        with self.assertRaisesRegex(ValueError, 'Empty index selection'):
            remeasure_targets([], ERRORED)


class CompositionTest(unittest.TestCase):
    def test_combined_coverage_and_source_evidence(self):
        with TemporaryDirectory() as directory:
            work = Path(directory)
            baseline = {'workloads': [{'id': str(i), 'build': {} if i >= 97 else {'error': 'old'}}
                                      for i in range(162)]}
            save(work / 'baseline.json', baseline)
            order = selection(baseline, True)[2]
            revision = {'composition': {'remeasure': {'indices': [10, 11]}}}
            save(work / 'revision.json', revision)
            rows = {i: {'id': str(i), 'build': {'error': 'failed'}, 'zx': [],
                        'clever': [{'error': 'failed'}] * 4, 'measured': '2026-12-19'}
                    for i in order}
            for index, row in rows.items():
                folder = work / 'zx' / str(index)
                folder.mkdir(parents=True)
                save(folder / 'measured.json', row)
            for name in ('fixed', 'expanded'):
                save(work / (name + '.json'), {})
            assemble(work / 'full.json', baseline, work / 'baseline.json', rows, revision, 'full162')
            full = read(work / 'full.json')
            self.assertEqual(full['attempted'], 162)
            self.assertEqual(full['ziran']['composition']['remeasure']['indices'], [10, 11])
            self.assertEqual(scope_check(full, dict(enumerate(baseline['workloads'])),
                                         dict(enumerate(full['workloads']))), 'full162')
            save(work / 'receipt.json', {name + '_sha256': digest(work / (name + '.json'))
                                         for name in ('full', 'fixed', 'expanded')})
            self.assertEqual(verified_rows(work, order), full['workloads'])
            save(work / 'zx/42/measured.json', {})
            with self.assertRaisesRegex(ValueError, 'Changed source measurement: 42'):
                verified_rows(work, order)
            save(work / 'full.json', {})
            with self.assertRaisesRegex(ValueError, 'Changed source report: full'):
                verified_rows(work, order)

    def test_existing_capture_is_never_modified(self):
        with TemporaryDirectory() as directory:
            work = Path(directory)
            with self.assertRaisesRegex(ValueError, 'Fresh output directory'):
                main(SimpleNamespace(work=work))
            self.assertEqual(list(work.iterdir()), [])


class VerifiedInlineTest(unittest.TestCase):
    MEASURED = {10: {'build': {'guest_implementation_inlined': True,
                               'guest_implementation_proof': 'unique unconditional wrapper call returning the callee result'}},
                11: {'build': {'guest_implementation_inlined': False,
                               'guest_implementation_proof': 'entered as its own compiled frame'}},
                32: {'build': {}},
                60: {'build': {'guest_implementation_inlined': None,
                               'guest_implementation_proof': 'unproven: no provably unconditional path to the callee'}}}

    def test_only_proven_verdicts_count(self):
        self.assertEqual(proven_inlined([10, 11, 32, 60], self.MEASURED), [10])

    def test_unproven_path_is_not_verified(self):
        self.assertEqual(proven_inlined([60], self.MEASURED), [])


class CopyLayoutTest(unittest.TestCase):
    def test_captured_folder_keeps_manifest_layout(self):
        with TemporaryDirectory() as directory:
            source = Path(directory) / 'source'
            (source / 'sdk' / 'modules').mkdir(parents=True)
            (source / 'sdk' / 'top.h').write_text('a')
            (source / 'sdk' / 'modules' / 'host.h').write_text('b')
            work = Path(directory) / 'work'
            work.mkdir()
            copy_captured_folder(source, work, 'sdk')
            copied = manifest(work / 'sdk')
            self.assertEqual(sorted(copied), ['modules/host.h', 'top.h'])
            self.assertEqual(copied['top.h'], manifest(source / 'sdk')['top.h'])

    def test_preflight_manifests_match_capture(self):
        # The real preflight of the retained verified capture, against both
        # recorded manifests, rehearsed with the actual copy helper.
        source = os.environ.get('CLEVERWASM_RETAINED_SOURCE')
        if not source:
            self.skipTest('set CLEVERWASM_RETAINED_SOURCE to the captured full162 directory')
        source = Path(source)
        with TemporaryDirectory() as directory:
            work = Path(directory) / 'work'
            work.mkdir()
            for folder in ['sdk', 'external-host-inputs']:
                copy_captured_folder(source, work, folder)
            revision = read(source / 'revision.json')
            verify_manifest(work / 'sdk', read(source / 'sdk.json'))
            verify_manifest(work / 'external-host-inputs',
                            revision['external_host']['captured_inputs'])


class ToolchainsTest(unittest.TestCase):
    def test_role_aliases_pinned_by_path_real_names_by_resolution(self):
        recorded = str(Path(sys.executable).resolve())
        entry = {'path': recorded, 'sha256': digest(Path(recorded))}
        revision = {'toolchains': {'python3': dict(entry),
                                   'external-host-compiler': dict(entry),
                                   'no-such-tool': {'path': recorded, 'sha256': '0' * 64}}}
        with self.assertRaisesRegex(AssertionError, 'no-such-tool'):
            verify_toolchains(revision)
        revision['toolchains']['no-such-tool']['sha256'] = entry['sha256']
        verify_toolchains(revision)
        revision['toolchains']['python3']['path'] = '/nowhere/tool'
        with self.assertRaisesRegex(AssertionError, 'python3'):
            verify_toolchains(revision)


if __name__ == '__main__':
    unittest.main()
