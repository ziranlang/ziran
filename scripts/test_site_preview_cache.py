"""Regression checks for the publishing runner's compiled previews."""

from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile

from site_preview_cache import PreviewCache, runner_cache


class PreviewCacheTest(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.addCleanup(runner_cache.cache_clear)
        self.root = Path(temporary.name)
        self.store = PreviewCache(self.root, sha256(b'inputs').hexdigest())
        self.stem = 'love-ts-gallery'
        self.files = {'.js': b'loader', '-web.zx': b'image', '.wasm': b'wasm',
                      '-native-module.mjs': b'module', '-native-theora-licenses.txt': b'licenses'}

    def test_round_trip_and_replacement(self):
        self.assertIsNone(self.store.load(self.stem))
        self.store.save(self.stem, self.files)
        self.assertEqual(self.store.load(self.stem), self.files)
        newer = PreviewCache(self.root, sha256(b'changed').hexdigest())
        self.assertIsNone(newer.load(self.stem))
        updated = {'.js': b'js', '-web.zx': b'new image'}
        newer.save(self.stem, updated)
        self.assertEqual(newer.load(self.stem), updated)
        self.assertIsNone(self.store.load(self.stem))
        self.assertEqual(len(list(self.root.iterdir())), 1)

    def test_invalid_or_incomplete_archive_cannot_supply_a_preview(self):
        self.store.save(self.stem, self.files)
        path = self.root / f'{self.stem}.zip'
        with ZipFile(path) as archive:
            signature = archive.comment
        with ZipFile(path, 'w') as archive:
            archive.comment = signature
            archive.writestr('.js', b'changed')
        self.assertIsNone(self.store.load(self.stem))
        path.write_bytes(b'interrupted')
        self.assertIsNone(self.store.load(self.stem))

    @patch.dict('os.environ', {'GITHUB_SHA': 'abc', 'CCACHE_DIR': '/ci/sdk-gallery',
                               'CLANG_FORMAT': 'clang-format', 'EMCC': 'emcc'}, clear=True)
    @patch('subprocess.check_output')
    def test_only_clean_pinned_builds_share_entries(self, read):
        def lookup(head=b'abc', dirty=b'', tree=b'sdk tree', compiler=b'emcc'):
            runner_cache.cache_clear()
            read.side_effect = [head, dirty, tree, compiler, b'node', b'format']
            return runner_cache()

        self.assertIsNone(lookup(head=b'other'))
        self.assertIsNone(lookup(dirty=b' M src/compiler'))
        first = lookup()
        self.assertEqual(first.key, lookup().key)
        self.assertNotEqual(first.key, lookup(tree=b'new pin').key)
        self.assertNotEqual(first.key, lookup(compiler=b'new toolchain').key)


if __name__ == '__main__':
    unittest.main()
