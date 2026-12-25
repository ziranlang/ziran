"""Check that saved benchmark summaries describe their exact measured inputs."""

import hashlib
import json
import math
from statistics import geometric_mean, median
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]
SUITES = ROOT / 'tests/benchmarks/suites'


class ReportIndex(unittest.TestCase):
    def test_indexed_reports(self):
        suites = json.loads((SUITES / 'run-status.json').read_bytes())['suites']
        for name, entry in suites.items():
            with self.subTest(suite=name):
                raw = (ROOT / entry['report']).read_bytes()
                self.assertEqual(hashlib.sha256(raw).hexdigest(), entry['sha256'])
                report = json.loads(raw)
                self.assertEqual(report['measured'], entry['measured'])
                for key in ('cases', 'workloads', 'metrics'):
                    if key in entry:
                        self.assertEqual(len(report[key]), entry[key])
                for key in ('matched', 'attempted', 'unknown', 'unpaired'):
                    if key in entry:
                        self.assertEqual(report[key], entry[key])
                if 'summary' in entry:
                    self.assertTrue((ROOT / entry['summary']).is_file())
                if name == 'jungle':
                    self.assertTrue(report['validation']['progress'])
                    self.assertEqual(set(report['scenarios']), {'zx01', 'zx01-aot'})
                    for mode, runs in report['scenarios'].items():
                        self.assertEqual(len(runs), entry['alternating_pairs'])
                        metrics = {m['id']: m['samples'][mode] for m in report['metrics']}
                        for i, run in enumerate(runs):
                            self.assertEqual(len(run), 20)
                            self.assertTrue(all(f['maxChannelError'] <= 8 for f in run))
                            self.assertEqual(metrics['startup'][i], run[0]['ms'])
                            self.assertEqual(metrics['memory'][i], max(f['peakKiB'] for f in run))
                            self.assertAlmostEqual(metrics['walk'][i], sum(f['ms'] for f in run[1:]))
                            self.assertAlmostEqual(metrics['scroll'][i],
                                round(sum(f['ms'] for f in run if f['kind'] == 'scroll'), 2))
                            self.assertTrue(all(f['kind'] in ('settle', 'tap', 'resize', 'scroll')
                                                for f in run))
                if name == 'shovey':
                    for key in ('configuration', 'speedup', 'verdict'):
                        self.assertEqual(report['performance'][key], entry[key])
                    self.assertTrue(report['validation']['passed'])
                    self.assertEqual(len(report['campaign_replay']['levels']), entry['levels'])
                    for side in ('zx', 'love'):
                        for series in (report['scenarios'][0], report['campaign_replay']):
                            self.assertEqual(len(series['runs'][side]), entry['alternating_pairs'])
                    times = report['performance']['median_us']
                    self.assertEqual(entry['verdict'],
                                     'met' if 2 * times['zx'] <= times['love'] else 'missed')
                if name == 'shovey-phases':
                    self.assertEqual(report['report_sha256'], suites['shovey']['sha256'])
                    for side in ('zx', 'love'):
                        self.assertEqual(len(report['samples'][side]), entry['samples_per_runtime'])

    def test_wasm4_linker_comparison(self):
        original = (SUITES / 'wasm4-attempt2-20261219.json').read_bytes()
        receipt = json.loads((SUITES / 'wasm4-attempt2-20261219-receipt.json').read_bytes())
        audit = json.loads((SUITES / 'wasm4-current-20261219-audit.json').read_bytes())
        comparison = json.loads((SUITES / 'web-numeric-root-20261219.json').read_bytes())
        self.assertEqual(receipt['status'], 'verified')
        self.assertEqual(hashlib.sha256(original).hexdigest(), receipt['sha256'])
        self.assertEqual(receipt['sha256'], audit['report_sha256'])
        stock = json.loads(original)
        self.assertEqual(len(stock['workloads']), 9)
        self.assertEqual(len(comparison['pairs']), 2)
        timed = warmups = 0
        ratios, stock_ratios = [], []
        for i, (work, ratio) in enumerate(zip(stock['workloads'], comparison['ratios'], strict=True)):
            self.assertEqual(work['name'], ratio['name'])
            expected = work['wasm4'][0]['hashes']
            self.assertEqual(len(expected), stock['samples'] + stock['warmups'])
            medians = {}
            for side in ('zx', 'wasm4'):
                samples = []
                self.assertEqual(len(work[side]), stock['pairs'])
                for batch in work[side]:
                    self.assertEqual(batch['hashes'], expected)
                    self.assertEqual(batch['reference_hashes'], expected)
                    self.assertEqual(len(batch['ms']), stock['samples'])
                    self.assertEqual(batch['ms'], [t / stock['timing']['repetitions']
                                                   for t in batch['elapsed_ms']])
                    samples.extend(batch['ms'])
                    timed += len(batch['ms'])
                    warmups += len(expected) - len(batch['ms'])
                self.assertTrue(all(math.isfinite(t) and t > 0 for t in samples))
                medians[side] = median(samples)
            stock_ratios.append(medians['zx'] / medians['wasm4'])
            self.assertAlmostEqual(stock_ratios[-1], audit['workloads'][i]['median_ratio'])
            times = {}
            for side in ('control', 'candidate'):
                samples = []
                for pair in comparison['pairs']:
                    rows = pair[side]['rows']
                    self.assertEqual(len(rows), len(stock['workloads']))
                    self.assertEqual(rows[i]['hashes'], expected)
                    self.assertEqual(len(rows[i]['ms']), 5)
                    samples.extend(rows[i]['ms'])
                self.assertTrue(all(math.isfinite(t) and t > 0 for t in samples))
                times[side] = median(samples)
                self.assertAlmostEqual(times[side], ratio[side + '_ms'])
            ratios.append(times['candidate'] / times['control'])
            self.assertAlmostEqual(ratios[-1], ratio['candidate_over_control'])
        self.assertEqual((timed, warmups), (audit['warm_samples'], audit['warmups']))
        self.assertEqual(timed + warmups, audit['checksum_validated_brackets'])
        self.assertAlmostEqual(geometric_mean(stock_ratios), audit['median_ratio_geomean'])
        self.assertAlmostEqual(geometric_mean(ratios), comparison['candidate_over_control'])
        draw = comparison['draw_only']
        self.assertEqual(draw['draws'], len(ratios) * (stock['samples'] + stock['warmups']))
        self.assertEqual(draw['each'], {'attempts': 1, 'success': 1, 'rejected': 0, 'interpreted': 0})

    def test_archived_shovey_evidence(self):
        phases = json.loads((SUITES / 'shovey-phases.json').read_bytes())
        scored = (SUITES / 'shovey.json').read_bytes()
        self.assertEqual(hashlib.sha256(scored).hexdigest(), phases['report_sha256'])
        for day in ('20261216', '20261217'):
            with self.subTest(day=day):
                prefix = f'shovey-current-{day}-'
                inputs = json.loads((SUITES / (prefix + 'inputs.json')).read_bytes())
                audit = json.loads((SUITES / (prefix + 'verification.json')).read_bytes())
                self.assertEqual(audit['performance']['configuration'], 'zx04-aot')
                for image in ('image', 'bench_image'):
                    self.assertEqual(inputs['artifacts']['zx'][image]['format'], 'ZX04')
                if 'capture' in inputs:
                    for key in ('report_sha256', 'phases_sha256'):
                        self.assertEqual(inputs['capture'][key], audit[key])


if __name__ == '__main__':
    unittest.main()
