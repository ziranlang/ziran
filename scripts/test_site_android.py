"""Check ordered, digest-protected Android probe and result downloads."""

import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import coverage_shards
import site_android


class AndroidShards(unittest.TestCase):
    def test_measured_report_round_trip(self):
        report = site_android.read_report()
        with tempfile.TemporaryDirectory() as scratch:
            site = Path(scratch)
            manifest = site / 'assets/android-coverage.json'
            with patch.object(coverage_shards, 'SITE', site), patch.object(site_android, 'REPORT', manifest):
                site_android.publish(report)
                self.assertEqual(site_android.read_report(), report)
                for path in site.rglob('*.json'):
                    self.assertLessEqual(path.stat().st_size, coverage_shards.LIMIT)
                urls = json.loads(manifest.read_text())['shards']
                key = 'probes' if any(p.get('types') for p in report['probes']) else 'results'
                path = site / urls[key][0].lstrip('/').split('?')[0]
                with path.open('ab') as out:
                    out.write(b' ')
                with self.assertRaisesRegex(ValueError, 'digest mismatch'):
                    site_android.read_report()


if __name__ == '__main__':
    unittest.main()
