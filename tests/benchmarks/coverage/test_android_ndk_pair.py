"""Reject invalid or incompatible evidence before pairing NDK measurements."""

from hashlib import sha256
import json
from pathlib import Path
import unittest

import android_ndk_pair as pairing
import android_system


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


class MotoReceiptsTest(unittest.TestCase):
    def system_identity(self, ref, evidence):
        arm = pairing.targets.ARM
        inputs, artifacts = evidence['inputs'], evidence['artifacts']
        files = {'android_system.py', 'native.py', 'android-ndk.json', 'ndk_behavior.py',
                 'ndk_targets.py', Path(ref.__file__).name}
        files.update(path.name for path in pairing.behavior.probe_inputs(ref.probe))
        files.update(Path(module.__file__).name for module in getattr(ref, 'INPUTS', ()))
        source = ref.probe.__name__.removeprefix('ndk_') + '.c'
        self.assertEqual(inputs[arm], ref.REFERENCE_INPUTS)
        self.assertEqual(artifacts[source], sha256(ref.device_program().encode()).hexdigest())
        return dict(pin=evidence['sha256'], source=artifacts[source], binary=artifacts[arm],
                    reference=inputs[arm], files={key: inputs[key] for key in files})

    def test_system_receipt_requires_the_physical_source_and_observer(self):
        ref = android_system.REFERENCES['mediaformat']
        evidence = json.loads(pairing.site_ndk.CAPTURES['mediaformat'][0].read_text())
        identity = self.system_identity(ref, evidence)
        self.assertNotEqual(identity['source'], evidence['artifacts']['calls.c'])
        self.assertEqual(set(identity['files']), {key for key in evidence['inputs']
                         if key.endswith(('.py', '.json'))} - {'ndk_process.py', 'ndk_conversions.py', 'ndk_stdio.py'})
        del evidence['inputs']['ndk_mediaformat_reference.py']
        with self.assertRaises(KeyError):
            self.system_identity(ref, evidence)

    def test_physical_outputs_and_samples_match_the_published_rows(self):
        root = Path(__file__).resolve().parent
        arm = pairing.targets.ARM
        # Five older paired benchmarks have no separate receipt in Git.
        # Every later physical capture must have a matching checked-in file.
        digest_only = {'engine', 'qualifiers', 'mediaformat', 'time64', 'pathparts'}
        receipts = root / 'android-ndk-moto'
        checked = set()
        for name, (asset, probe, _) in pairing.site_ndk.CAPTURES.items():
            benchmark = json.loads((root / asset.name).read_text())
            receipt = receipts / (name + '.json')
            if 'moto_capture' not in benchmark['artifacts']:
                self.assertFalse(receipt.exists(), f'Unpaired physical receipt for {name}')
                continue
            if name in digest_only and not receipt.exists():
                continue
            with self.subTest(probe=name):
                checked.add(name)
                evidence = json.loads(asset.read_text())
                pairing.site_ndk.check_benchmark(evidence, benchmark)
                inputs, artifacts = evidence['inputs'], evidence['artifacts']
                self.assertEqual(pairing.behavior.digest(receipt), artifacts['moto_capture'])
                probe_files = {p.name: inputs[p.name] for p in pairing.behavior.probe_inputs(probe)}
                if name in android_system.REFERENCES:
                    ref = android_system.REFERENCES[name]
                    self.assertIs(ref.probe, probe)
                    identity = self.system_identity(ref, evidence)
                elif pairing.site_ndk.PAIRED_DRIVERS.get(name, '').startswith('android_lp32.py '):
                    files = {key: inputs[key] for key in ('android_lp32.py', 'android-ndk.json',
                                                         'ndk_behavior.py', 'ndk_targets.py', 'native.py')}
                    files.update(probe_files)
                    files.update({k: artifacts[k] for k in ('calls.c', arm)})
                    identity = dict(pin=evidence['sha256'], header=getattr(probe, 'HEADER', None),
                                    archives=inputs[arm], files=files)
                else:
                    identity = dict(pin=evidence['sha256'], source=artifacts['calls.c'], binary=artifacts[arm],
                                    probe=probe_files, inventory=inputs['native.py'], runner=inputs['ndk_targets.py'],
                                    harness=inputs['ndk_behavior.py'], benchmark=inputs['android_ndk.py'])
                raw, times, device = pairing.behavior.read_moto(receipt, identity, 9)
                self.assertEqual(device, evidence['device'])
                self.assertEqual(times[arm], benchmark['benchmark']['samples_ns'][arm])
                output = probe.parse(raw[arm])
                pairing.behavior.check_moto_results(probe, set(probe.groups()), output)
                expected = {pairing.targets.exported_name(arm, key): values for key, values in output.items()}
                reported = {r['id'].split(':')[1].split('@@')[0]: r['reference'] for r in evidence['results']
                            if r['id'].startswith(arm + '/')}
                self.assertEqual(reported, expected)
        # Preserve the original required set even if a report or digest disappears.
        required = {'aeabi', 'pagealloc', 'rawcalls', 'rawsignals', 'rawwaits', 'rawfds', 'rawconnect',
                    'rawaffinity', 'rawcpu', 'rawtimers', 'usable', 'ioctl', 'ifrelease', 'logmask',
                    'assertions', 'cxxabi', 'socketops', 'filelocks', 'watchqueues', 'sigdelivery', 'threadexit'}
        self.assertLessEqual(required, checked)


if __name__ == '__main__':
    unittest.main()
