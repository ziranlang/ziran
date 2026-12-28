"""Check ARM64 receipt constraints without reserving or contacting a phone."""

import json
import os
from pathlib import Path
import unittest
from unittest.mock import patch

import android_arm64 as driver


class Arm64Receipts(unittest.TestCase):
    def setUp(self):
        self.probe = driver.behavior.extra_program(logmask=True)
        # Use a real, previously measured output to exercise the parser. The
        # ARMv7 receipt itself must never pass as ARM64 evidence.
        path = Path(__file__).parent / 'android-ndk-moto/logmask.json'
        self.saved = json.loads(path.read_text())
        self.identity = dict(abi=driver.ABI, source=self.saved['identity']['source'])
        self.device = dict(machine='aarch64', abi='arm64-v8a', model='unit test', api=33, transport='usb')
        self.payload = dict(self.saved, identity=self.identity, device=self.device)

    def test_armv7_receipt_rejected(self):
        with self.assertRaisesRegex(ValueError, 'inputs'):
            driver.validate(self.saved, self.identity, self.probe)
        with self.assertRaisesRegex(ValueError, 'physical'):
            driver.check_device(self.saved['device'])

    def test_hardware_and_transport(self):
        for field, value in [('machine', 'armv7l'), ('abi', 'armeabi-v7a'), ('model', ' '),
                             ('api', True), ('api', 20), ('transport', 'unknown')]:
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, 'physical'):
                driver.check_device(dict(self.device, **{field: value}))

    def test_complete_output_and_exact_positive_sample_count(self):
        result = driver.validate(self.payload, self.identity, self.probe)
        self.assertEqual(result, self.probe.parse(self.saved['output']))
        samples = self.saved['samples_ns']
        for times in (samples[:-1], samples + [1], [True] + samples[1:], [0] + samples[1:]):
            with self.subTest(times=times), self.assertRaisesRegex(ValueError, 'timings'):
                driver.validate(dict(self.payload, samples_ns=times), self.identity, self.probe)
        for text in ('', self.saved['output'].replace(' 1', ' 0', 1)):
            with self.assertRaises(ValueError):
                driver.validate(dict(self.payload, output=text), self.identity, self.probe)

    def test_reject_input_drift_and_existing_receipts_before_launch(self):
        with self.assertRaisesRegex(ValueError, 'inputs'):
            driver.validate(self.payload, dict(self.identity, source='different'), self.probe)
        with self.assertRaises(FileExistsError):
            driver.run('base', None, None, None, None, Path(__file__), 'unused')

    def test_no_implicit_device_and_no_incompatible_suites(self):
        with patch.dict(os.environ, ANDROID_SERIAL=''), self.assertRaisesRegex(ValueError, 'reserved'):
            driver.measure(None, 'unused')
        self.assertTrue(set(driver.PROGRAMS).isdisjoint({'traps', 'segments', 'assertions', 'cxxabi',
                                                         'msgctl', 'semctl', 'shmctl', *driver.reference.EXTRA}))
        self.assertIn('base', driver.PROGRAMS)


if __name__ == '__main__':
    unittest.main()
