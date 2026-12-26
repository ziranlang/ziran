"""Small checks for the oracle and statistical/size contract; no timing suites."""
import gzip
import io
import json
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import MagicMock, patch

import freeze_sdk
import run


class Contract(unittest.TestCase):
    def test_core_scans_use_each_translation_units_flags(self):
        plan = ('cc -O2 -Isrc -c src/zx/execute.c -o build/zx-core-execute.o\n'
                'cc -Os -Isrc -o build/zx-core build/zx-core-execute.o src/zx/launch.c -lm')
        scans = [freeze_sdk.dependency_scan(line) for line in freeze_sdk.core_recipes(plan)]
        self.assertEqual(scans, [['cc', '-MM', '-O2', '-Isrc', 'src/zx/execute.c'],
                                 ['cc', '-MM', '-Os', '-Isrc', 'src/zx/launch.c']])
        with self.assertRaises(KeyError):
            freeze_sdk.core_recipes(plan.splitlines()[1])

    def test_index_oracle_at_wraps(self):
        for n in (0, 1, 2, 255, 256, 257, 513, 2000):
            values, total = [0] * 256, 0
            for i in range(n):
                values[i % 256] = i & 65535
                total = (total + values[(i * 7) % 256]) & 65535
            self.assertEqual(run.oracle(6, n), f'{total}\n'.encode())

    def test_reference_boundaries(self):
        self.assertEqual(run.oracle(0, 0), b'Hello, world!\n')
        self.assertEqual(run.oracle(4, 3), b'288\n')
        self.assertEqual(run.oracle(8, 1), b'32640\n')
        self.assertEqual(run.oracle(7, 0), b'63488\n')
        self.assertEqual(run.oracle(7, 0, b''), b'0\n')
        self.assertEqual(run.oracle(7, 2000, b'\x00\xff\n'), b'265\n')
        self.assertEqual(run.oracle(2, 32), b'496\n')

    def test_statistical_definition_keeps_tail(self):
        values = list(range(1, 33))
        self.assertEqual(run.summary(values), dict(n=32, median=16.5, p95=31,
                                                 minimum=1, maximum=32))

    def test_gzip_is_timestamp_and_filename_independent(self):
        path = Path(__file__)
        target = io.BytesIO()
        with gzip.GzipFile(filename='', fileobj=target, mode='wb', mtime=0,
                           compresslevel=9) as stream:
            stream.write(path.read_bytes())
        self.assertEqual(run.footprint(path)['gzip_9'], len(target.getvalue()))
        self.assertEqual(gzip.decompress(target.getvalue()), path.read_bytes())
        with unittest.mock.patch.object(run.gzip, 'GzipFile', side_effect=AssertionError):
            self.assertEqual(run.footprint(path)['gzip_9'], len(target.getvalue()))

    def test_timeout_stops_and_preserves_partial_evidence(self):
        # A timeout must never leave samples eligible for a comparison report.
        output = MagicMock()
        stream = io.StringIO()
        output.open.return_value.__enter__.return_value = stream
        report = {'matrix': {'hello': {'c': {'samples': [{'pair': 0}]}}}}
        error = subprocess.TimeoutExpired(['compiler', 'encode'], 30,
                                          output=b'partial stdout', stderr=b'lock wait')
        with patch('sys.stderr', io.StringIO()), self.assertRaises(SystemExit) as stopped:
            run.abort_capture(report, output, error, phase='preparation build')
        self.assertEqual(stopped.exception.code, 1)
        evidence = json.loads(stream.getvalue())
        self.assertIn('invalid', evidence['capture_status'])
        self.assertEqual(evidence['failure']['timeout_seconds'], 30)
        self.assertEqual(evidence['failure']['stderr'], 'lock wait')
        self.assertEqual(evidence['matrix']['hello']['c']['samples'], [{'pair': 0}])

    def test_matching_stdout_cannot_hide_failed_exit(self):
        with self.assertRaises(subprocess.CalledProcessError) as failed:
            run.run([sys.executable, '-c',
                     'import sys; print("Hello, world!"); sys.stderr.write("failed"); sys.exit(7)'])
        self.assertEqual(failed.exception.returncode, 7)
        self.assertEqual(failed.exception.stdout, b'Hello, world!\n')
        self.assertEqual(failed.exception.stderr, b'failed')


if __name__ == '__main__':
    unittest.main()
