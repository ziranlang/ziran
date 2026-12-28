from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import camera_keys


class CameraKeysTest(unittest.TestCase):
    def test_key_names_and_types(self):
        with TemporaryDirectory() as tmp:
            probes = camera_keys.build(Path(tmp).resolve())['probes']
        self.assertEqual({k: len(p['ids']) for k, p in probes.items()}, {
            'CameraCharacteristicsKeys0': 74, 'CameraCharacteristicsKeys72': 54,
            'CaptureResultKeys0': 74, 'CaptureResultKeys72': 32, 'CaptureRequestKeys0': 71})
        rows = [(key, line) for p in probes.values()
                for key, line in zip(p['ids'], p['output'].splitlines(), strict=True)]
        results = dict(rows)
        self.assertEqual(len(results), 305)
        self.assertEqual(len(results), len(rows))
        self.assertEqual(sum(':' in key for key in results), 299)
        for outer, field, value in [('CameraCharacteristics', 'CONTROL_AE_COMPENSATION_STEP',
                                     'android.control.aeCompensationStep'),
                                    ('CaptureResult', 'CONTROL_AE_MODE', 'android.control.aeMode'),
                                    ('CaptureRequest', 'CONTROL_AE_MODE', 'android.control.aeMode')]:
            owner = camera_keys.PACKAGE + outer
            self.assertEqual(results[f'{owner}#{field}:L{owner}$Key;'], f'{value}/{outer}.Key({value})')
            for method in ('getName', 'toString'):
                self.assertIn(f'{owner}$Key#{method}()Ljava/lang/String;', results)
