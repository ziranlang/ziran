"""Check that saved benchmark summaries describe their exact measured inputs."""

import hashlib
import json
from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[2]
SUITES = ROOT / 'plans/zx01/suites'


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
                if name == 'shovey':
                    for key in ('configuration', 'speedup', 'verdict'):
                        self.assertEqual(report['performance'][key], entry[key])
                if name == 'shovey-phases':
                    self.assertEqual(report['report_sha256'], suites['shovey']['sha256'])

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
