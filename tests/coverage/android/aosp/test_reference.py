from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import reference


class AndroidSources(unittest.TestCase):
    def test_wrong_archive_rejected_before_compilation(self):
        with TemporaryDirectory() as tmp:
            archive = Path(tmp) / 'sources.zip'
            archive.write_bytes(b'invalid')
            with patch.object(reference, 'ARCHIVE', archive), self.assertRaisesRegex(ValueError, 'pin'):
                reference.build(Path(tmp))
            self.assertFalse((Path(tmp) / 'classes').exists())

    def test_probes(self):
        with TemporaryDirectory() as tmp:
            directory = Path(tmp)
            probes = reference.build(directory)['probes']
            ids = {key for probe in probes.values() for key in probe['ids']}
            self.assertEqual(len(ids), 18)
            self.assertEqual(sum('(' in key for key in ids), 15)
            self.assertIn('android/graphics/Color#argb(IIII)I', ids)
            self.assertIn('android/view/View$MeasureSpec#toString(I)Ljava/lang/String;', ids)
            self.assertEqual(probes['PackedColor']['output'].splitlines()[-1], '231')
            self.assertEqual(probes['ViewSizing']['output'].splitlines()[1], 'MeasureSpec: AT_MOST 48')
            self.assertEqual(probes['BleConfiguration']['output'], 'true\n' * 9)
            classes = directory / 'classes'
            (classes / 'android/graphics/Color.class').unlink()
            with reference.ZipFile(reference.sdk.resolve_jar(reference.sdk.load_pin())) as jar:
                with self.assertRaises(FileNotFoundError):
                    reference.verify_probe('PackedColor', classes, jar)
