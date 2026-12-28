"""Reject invalid or incompatible evidence before pairing static NDK measurements."""

import json
import unittest

import android_ndk_pair as pairing


class PairingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = json.loads(pairing.site_ndk.REPORT.read_text())['results']

    def setUp(self):
        path, self.probe, _ = pairing.site_ndk.CAPTURES['listeners']
        self.report = json.loads(path.read_text())
        self.timing = json.loads((pairing.ROOT / 'tests/benchmarks/coverage' / path.name).read_text())

    def read(self):
        return pairing.read_host(self.probe, self.base, self.report, self.timing)

    def test_reject_different_observer_even_when_metadata_agrees(self):
        for data in (self.report, self.timing):
            data['inputs']['ndk_targets.py'] = '0' * 64
        with self.assertRaisesRegex(ValueError, 'Host measurement used a different'):
            self.read()

    def test_reject_truncated_sample_series(self):
        self.timing['benchmark']['samples_ns']['native'].pop()
        with self.assertRaisesRegex(ValueError, 'Incomplete NDK benchmark samples'):
            self.read()

    def test_reject_different_compiler_in_timing(self):
        self.timing['inputs']['ziran-compile'] = '0' * 64
        with self.assertRaisesRegex(ValueError, 'timings disagree'):
            self.read()

    def test_reject_relabelled_reference(self):
        self.report['results'][0]['arguments'][0] += ' changed'
        with self.assertRaisesRegex(ValueError, 'outcomes disagree'):
            self.read()

    def test_reject_duplicate_physical_reference(self):
        self.report['abis'].append(pairing.targets.ARM)
        with self.assertRaisesRegex(ValueError, 'host benchmark only'):
            self.read()

    def test_reject_disagreement_between_shared_executor_values(self):
        self.report['results'][0]['executors']['zx']['values'][0] = 0
        with self.assertRaisesRegex(ValueError, 'Inconsistent zx output'):
            self.read()


if __name__ == '__main__':
    unittest.main()
