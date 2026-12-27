"""Reject mixed Workbook binaries, invalid measurements and swapped launch samples."""
import json
from pathlib import Path
from threading import Event
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import launch_pairs as pairs


class LaunchPairsTest(unittest.TestCase):
    def setUp(self):
        results = Path(__file__).resolve().parent/'results'
        with (results/'workbook-launch.jsonl').open() as stream:
            self.rows = [json.loads(next(stream)) for _ in range(2)]
        provider = json.loads((results/'gnumeric-chart-BA.json').read_text())['provider']
        for row in self.rows:
            row['provider'] = dict(provider)

    def test_provider(self):
        pairs.validate_inputs(self.rows)
        self.rows[1]['provider']['sha256'] = '0'*64
        with self.assertRaisesRegex(ValueError, 'provider changed'):
            pairs.validate_inputs(self.rows)
        self.rows[1]['provider']['sha256'] = 'z'*64
        with self.assertRaisesRegex(ValueError, 'invalid or missing'):
            pairs.validate_inputs(self.rows)
        del self.rows[1]['provider']
        with self.assertRaisesRegex(ValueError, 'invalid or missing'):
            pairs.validate_inputs(self.rows)

    def test_samples(self):
        sample = self.rows[1]['samples']['2'][0]
        for key, value in [('private', sample['pss']+1), ('image_pss', 0),
                           ('frame_ms', float('nan')), ('edit_ms', -1)]:
            with self.subTest(key=key), patch.dict(sample, {key: value}):
                with self.assertRaisesRegex(ValueError, 'invalid'):
                    pairs.validate_inputs(self.rows)

    def test_checkpoint_peak(self):
        samples = self.rows[0]['samples']
        first = samples['1'][0]
        group = samples['2']
        first['combined_peak'] = group[-1]['combined_peak'] = 1
        first['peak_to_frame'] = first['pss'] + 1
        self.assertEqual(pairs.include_checkpoints(samples), 2)
        self.assertEqual(first['combined_peak'], first['peak_to_frame'])
        self.assertEqual(group[-1]['combined_peak'], sum(p['pss'] for p in group))
        self.assertEqual(pairs.include_checkpoints(samples), 0)
        first['combined_peak'] = group[-1]['combined_peak'] + 1
        self.assertEqual(pairs.include_checkpoints(samples), 1)
        self.assertEqual(group[-1]['combined_peak'], first['combined_peak'])
        for key in ('combined_peak', 'peak_to_frame'):
            with patch.dict(first, {key: 0}), self.assertRaisesRegex(ValueError, 'peak'):
                pairs.include_checkpoints(samples)

    def test_first_frame(self):
        with patch.object(pairs.pilot, 'tree', return_value=[7, 8]), \
             patch.object(pairs.pilot, 'rollup', side_effect=lambda pid: {'Pss': 20, 'SwapPss': pid-7}):
            with self.assertRaisesRegex(RuntimeError, 'swap before first frame'):
                pairs.pilot.launch_pss(7)

    def test_swapped_helper(self):
        app = {'proc': SimpleNamespace(pid=7)}
        stop = Event()
        stop.wait = lambda delay: stop.set()
        with patch.object(pairs, 'tree', return_value=[7, 8]), \
             patch.object(pairs, 'rollup', side_effect=lambda pid: {'Pss': 20, 'SwapPss': pid-7}):
            with self.assertRaisesRegex(RuntimeError, 'swap during peak'):
                pairs.monitor([app], stop, {})


if __name__ == '__main__':
    unittest.main()
