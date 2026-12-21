#!/usr/bin/env python3
"""Focused acceptance and tamper tests for the separate CPU replay evidence."""

import copy
import hashlib
import json
from pathlib import Path
import unittest
from unittest import mock

import replay

REPORT = Path(__file__).resolve().parents[4] / 'site/assets/shovey-replay-linux.json'
ARCHIVED_REPORT = Path(__file__).with_name('replay-length-of-linux.json')
COMPARISON_REPORT = Path(__file__).with_name('replay-comparison-linux.json')


class ReplayEvidenceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.report = replay.load_json(REPORT)

    def reject(self, mutate):
        data = copy.deepcopy(self.report)
        mutate(data)
        with self.assertRaises((ValueError, TypeError)):
            replay.validate(data)

    def test_accept_recorded_samples(self):
        replay.validate(self.report)
        totals = self.report['summary']['median_cpu_ms']
        self.assertEqual(totals['candidate']['total'], 11705.415)
        self.assertEqual(totals['baseline']['total'], 14349.262)
        self.assertEqual(totals['love']['total'], 116.232)
        self.assertEqual(self.report['build']['native_functions'], 914)
        self.assertEqual(self.report['build']['candidate_revision'],
                         '6f58cd1e02154c50207ab01ac159e89d359d3377')
        self.assertEqual(replay.sample_digest(self.report['rounds']),
                         '00eec2169d24257fb95e2a7a68f8d0260c5dd2dcc42165db8f50d472ecef789a')
        self.assertEqual([r['order'] for r in self.report['rounds']], [
            ['candidate', 'baseline', 'love'], ['love', 'baseline', 'candidate'],
            ['baseline', 'love', 'candidate'], ['candidate', 'love', 'baseline'],
            ['love', 'candidate', 'baseline'], ['baseline', 'candidate', 'love'],
        ])

    def test_preserve_direct_comparison_batch(self):
        self.assertEqual(hashlib.sha256(COMPARISON_REPORT.read_bytes()).hexdigest(),
                         'b6ce80d20ff7cd25892342d5b89ee1571db18c7fb2aadd79aa54202c6a581ab6')
        report = replay.validate(replay.load_json(COMPARISON_REPORT))
        totals = report['summary']['median_cpu_ms']
        self.assertEqual(totals['candidate']['total'], 17052.779)
        self.assertEqual(totals['baseline']['total'], 17844.33)
        self.assertEqual(totals['love']['total'], 111.807)
        self.assertEqual(report['build']['native_functions'], 914)
        self.assertEqual(report['build']['candidate_revision'],
                         '575746e40bf3fab7698c8a5e92854c4169f4d73d')
        self.assertEqual(replay.sample_digest(report['rounds']),
                         '6fd9f8cb9af669de50701952e685ac9fbc055b5adaca44306bbf15c95429b7fa')

    def test_preserve_completed_length_comparison(self):
        raw = ARCHIVED_REPORT.read_bytes()
        self.assertEqual(hashlib.sha256(raw).hexdigest(),
                         'd5eacf736e083834f0881167bad149b326cada997f0361ec57a97e48d88d0441')
        archived = replay.validate(replay.load_json(ARCHIVED_REPORT))
        self.assertEqual(replay.sample_digest(archived['rounds']),
                         'bff986ec9f7d7067a095fd5d960e7abad160f280df53036d2d30d7ac22866b93')

    def test_match_the_published_workload_and_participants(self):
        self.reject(lambda r: r.update(id='another-game'))
        self.reject(lambda r: r.update(measured_date='2026-02-30'))
        self.reject(lambda r: r['replay'].update(actions=25791))
        self.reject(lambda r: r['replay'].update(boards=175, state_serialization=
                    '175 board lines joined by LF with a trailing LF'))
        self.reject(lambda r: r['environment'].update(jit_active_verified=False))
        self.reject(lambda r: r['environment'].update(stock_love_package='11.4-1'))

    def test_build_identities_match_completed_records(self):
        expected = {
            'baseline_image_sha256': '4348294b3e39d4311478c0463405de577724caf3deeed2b117524f9b39728815',
            'image_sha256': '3648101df1e3c2cd3c20461244524f15ea012efbb940f28bd94260beb9a8d669',
            'baseline_executable_sha256': '6c74250be5cd844d402f6248d0c9e10782e119c0bec3d54f71b7981d8088cde7',
            'candidate_executable_sha256': '3360a65b3e0a8d3b0f72a8e1b9ae47c629acc3204cd0a597df1f6315142bfebd',
            'baseline_compiler_sha256': 'd2ea26d5f171d420222c80ba0a94d5c53fecd67376997e08b9865a627389587b',
            'candidate_compiler_sha256': '181c1baa7881680f300b927deb8f00f5432c72726c4da324bdff6c3450151b66',
        }
        for key, value in expected.items():
            with self.subTest(key=key):
                self.assertEqual(self.report['build'][key], value)

    def test_reject_modified_raw_sample_even_with_recomputed_summary(self):
        def change(data):
            values = data['rounds'][0]['samples'][0]['cpu_ms']
            values[0] += 1
            values[4] += 1
            data['summary'] = replay.summarize(data['rounds'])
        self.reject(change)

    def test_reject_missing_round_or_sample(self):
        self.reject(lambda d: d['rounds'].pop())
        self.reject(lambda d: d['rounds'][0]['samples'].pop())

    def test_reject_rotating_order_changes(self):
        self.reject(lambda d: d['rounds'][0]['order'].reverse())
        self.reject(lambda d: d['rounds'][0]['samples'].reverse())

    def test_reject_invalid_times(self):
        for value in (-1, 0, float('nan'), float('inf'), True, '1'):
            with self.subTest(value=repr(value)):
                self.reject(lambda d: d['rounds'][0]['samples'][0]['cpu_ms'].__setitem__(0, value))

    def test_reject_changed_totals_and_summary(self):
        self.reject(lambda d: d['rounds'][0]['samples'][0]['cpu_ms'].__setitem__(4, 1))
        self.reject(lambda d: d['summary']['candidate_over_love'].__setitem__('total', 1))

    def test_reject_state_and_workload_changes(self):
        self.reject(lambda d: d['replay'].__setitem__('boards', 175))
        self.reject(lambda d: d['replay'].__setitem__('actions', -1))
        self.reject(lambda d: d['replay'].__setitem__('state_serialization', 'no trailing LF'))
        self.reject(lambda d: d['rounds'][0]['samples'][0].__setitem__('state_digest_prefix', '0' * 10))
        self.reject(lambda d: d['rounds'][0]['samples'][0].__setitem__('state_sha256', '0' * 64))
        self.reject(lambda d: d['rounds'][0]['samples'][0].__setitem__(
            'state_sha256', d['replay']['state_sha256'][:10] + '0' * 54))

    def test_reject_false_provenance_and_scope(self):
        self.reject(lambda d: d.__setitem__('status', 'verified-executables'))
        self.reject(lambda d: d['build'].__setitem__('executables_retained', True))
        self.reject(lambda d: d['provenance'].__setitem__('output_sha256', '0' * 64))
        self.reject(lambda d: d['environment'].__setitem__('jit_active_verified', 'true'))
        self.reject(lambda d: d['measurement'].__setitem__('unit', 'us'))
        self.reject(lambda d: d['build'].__setitem__('compiler_source_revision', 'unknown'))
        self.reject(lambda d: d['build'].__setitem__('baseline_image_sha256', 'unknown'))
        self.reject(lambda d: d['build'].__setitem__('baseline_compiler_sha256', 'unknown'))
        self.reject(lambda d: d['build'].__setitem__('candidate_compiler_sha256', 'unknown'))
        self.reject(lambda d: d['provenance'].__setitem__('stock_executable_sha256', 'unknown'))
        self.reject(lambda d: d['provenance']['input_sha256'].__setitem__('campaign', 'unknown'))
        self.reject(lambda d: d['provenance']['input_sha256'].__setitem__('actions_lua', '0' * 64))
        self.reject(lambda d: d['build'].__setitem__('native_functions', 915))

    def test_reject_unallowlisted_metadata(self):
        self.reject(lambda d: d.__setitem__('source_path', 'private'))
        self.reject(lambda d: d['rounds'][0]['samples'][0].__setitem__('command', 'private'))
        self.reject(lambda d: d['provenance'].__setitem__('session_id', 'private'))

    def test_reject_duplicate_json_keys(self):
        with mock.patch.object(Path, 'read_text', return_value='{"status": 1, "status": 2}'):
            with self.assertRaisesRegex(ValueError, 'duplicate'):
                replay.load_json(Path('unused'))

    def test_accept_similarly_measured_report(self):
        data = copy.deepcopy(self.report)
        data['build']['candidate_revision'] = '1234567'
        values = data['rounds'][0]['samples'][0]['cpu_ms']
        values[0] += 1
        values[4] += 1
        data['summary'] = replay.summarize(data['rounds'])
        data['provenance']['samples_sha256'] = replay.sample_digest(data['rounds'])
        replay.validate(data)

    def test_reject_duplicate_participant_and_repeated_orders(self):
        self.reject(lambda d: d['rounds'][0]['order'].__setitem__(
            0, d['rounds'][0]['order'][1]))
        def repeat(data):
            data['rounds'][1]['order'] = data['rounds'][0]['order'][:]
            by_id = {s['participant']: s for s in data['rounds'][1]['samples']}
            data['rounds'][1]['samples'] = [by_id[k] for k in data['rounds'][1]['order']]
            data['provenance']['samples_sha256'] = replay.sample_digest(data['rounds'])
        self.reject(repeat)

    def test_reject_distinct_orders_with_unbalanced_positions(self):
        def unbalance(data):
            # Three distinct orders still put the baseline second twice.
            data['rounds'] = data['rounds'][:3]
            data['measurement']['rounds'] = 3
            data['summary'] = replay.summarize(data['rounds'])
            data['provenance']['samples_sha256'] = replay.sample_digest(data['rounds'])
        self.reject(unbalance)

    def test_reject_repeated_orders_even_when_positions_are_balanced(self):
        def duplicate(data):
            for i, row in enumerate(data['rounds']):
                order = ['candidate', 'baseline', 'love']
                row['order'] = order[i % 3:] + order[:i % 3]
                samples = {sample['participant']: sample for sample in row['samples']}
                row['samples'] = [samples[key] for key in row['order']]
            data['provenance']['samples_sha256'] = replay.sample_digest(data['rounds'])
        self.reject(duplicate)

    def test_reject_full_state_mismatch_with_valid_sample_checksum(self):
        def change(data):
            data['rounds'][0]['samples'][0]['state_sha256'] = (
                data['replay']['state_sha256'][:10] + '0' * 54)
            data['provenance']['samples_sha256'] = replay.sample_digest(data['rounds'])
        self.reject(change)

    def test_import_never_overwrites_existing_report(self):
        before = REPORT.read_bytes()
        with mock.patch('sys.argv', ['replay.py', 'import', str(REPORT), str(REPORT)]):
            self.assertEqual(replay.main(), 1)
        self.assertEqual(REPORT.read_bytes(), before)

    def test_import_validates_before_creating_output(self):
        with mock.patch('sys.argv', ['replay.py', 'import', 'unused', 'unused-output']):
            with mock.patch.object(replay, 'load_json', return_value={'invalid': True}):
                with mock.patch.object(Path, 'open') as output:
                    self.assertEqual(replay.main(), 1)
                    output.assert_not_called()

    def test_import_public_report_without_changing_samples(self):
        output = mock.mock_open()
        with mock.patch('sys.argv', ['replay.py', 'import', 'unused', 'new-output']):
            with mock.patch.object(replay, 'load_json', return_value=self.report):
                with mock.patch.object(Path, 'open', output):
                    self.assertEqual(replay.main(), 0)
        output.assert_called_once_with('x')
        saved = json.loads(output().write.call_args.args[0])
        self.assertEqual(saved, self.report)


if __name__ == '__main__':
    unittest.main()
