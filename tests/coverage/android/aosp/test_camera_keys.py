from hashlib import sha256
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

    def test_camera_artifacts(self):
        camera_keys.generate_header()
        pin = camera_keys.sdk.load_pin()
        jar = camera_keys.sdk.resolve_jar(pin)
        with camera_keys.ZipFile(camera_keys.ARCHIVE) as sources, camera_keys.ZipFile(jar) as platform:
            _, values = camera_keys.extract(sources, platform)
        fixtures = camera_keys.batches(values)
        hashes = {name + '.java': sha256(probe.pop('source').encode()).hexdigest()
                  for name, probe in fixtures.items()}
        camera_keys.check_batches(fixtures, hashes, values)
        name = 'CameraCharacteristicsKeys0'
        for key in ('classes/android/util/Rational.class', 'patch/java/lang/Class.class'):
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, 'dependency'):
                camera_keys.check_batches(fixtures, {**hashes, key: '0' * 64}, values)
        with self.assertRaisesRegex(ValueError, 'batches'):
            camera_keys.check_batches({**fixtures, 'Other': fixtures[name]}, hashes, values)
        with self.assertRaisesRegex(ValueError, 'metadata result'):
            camera_keys.check_batches(fixtures, {**hashes, name + '.java': '0' * 64}, values)
        fixtures[name]['ids'].reverse()
        with self.assertRaisesRegex(ValueError, 'metadata result'):
            camera_keys.check_batches(fixtures, hashes, values)
