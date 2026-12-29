from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

import versions


class AndroidVersionsTest(unittest.TestCase):
    def test_pinned_versions(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = versions.build(root)['probes']
            jar = versions.sdk.resolve_jar(versions.sdk.load_pin())
            with ZipFile(versions.ARCHIVE) as archive, ZipFile(jar) as platform:
                _, values, ids = versions.extract(archive, platform)
            self.assertEqual(versions.HEADER.read_text(), versions.version_table(values))
            self.assertEqual((len(values), len(set(values.values())), len(ids)), (40, 38, 53))
            artifacts = {p.relative_to(root).as_posix(): sha256(p.read_bytes()).hexdigest()
                         for p in root.rglob('*') if p.is_file()}
            versions.check_batches(probes, artifacts, values, ids)
            with self.assertRaisesRegex(ValueError, 'dependencies'):
                versions.check_batches(probes, {**artifacts, 'patch/Other.class': '0' * 64}, values, ids)
            with self.assertRaisesRegex(ValueError, 'probe'):
                versions.check_batches(probes, {**artifacts, versions.NAME + '.java': '0' * 64}, values, ids)
            probes[versions.NAME]['ids'].reverse()
            with self.assertRaisesRegex(ValueError, 'probe'):
                versions.check_batches(probes, artifacts, values, ids)
