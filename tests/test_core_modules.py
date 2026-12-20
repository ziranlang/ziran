"""Exercise live and pinned source discovery against real Git ignore rules."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import core_modules


class ModuleSources(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.git('init', '-q', '--initial-branch=master')

    def git(self, *args):
        subprocess.run(['git', '-C', self.root, *args], check=True)

    def test_working_tree_and_pin(self):
        tracked = self.root / '.hidden.ts'
        tracked.write_text('original')
        deleted = self.root / 'deleted.c'
        deleted.write_text('removed')
        self.git('add', '-f', tracked.name, deleted.name)
        self.git('-c', 'user.name=Waozi', '-c', 'user.email=waozi@proton.me',
                 'commit', '-qm', 'Fixture')
        deleted.unlink()
        tracked.write_text('edited')
        (self.root / '.gitignore').write_text('*.ts\n!keep.ts\n')
        (self.root / 'ignored.ts').write_text('ignored')
        (self.root / 'keep.ts').write_text('included')
        (self.root / '.git/info/exclude').write_text('local.c\n')
        (self.root / 'local.c').write_text('excluded')
        visible = self.root / 'new\nsource.c'
        visible.write_text('new')
        self.assertEqual(dict(core_modules.sources(self.root)), {
            tracked: 'edited', self.root / 'keep.ts': 'included', visible: 'new'})
        self.assertEqual(dict(core_modules.sources(self.root, 'HEAD')), {
            tracked: 'original', deleted: 'removed'})

    def test_missing_module_does_not_use_parent_repository(self):
        child = self.root / 'module'
        child.mkdir()
        (child / 'zx-package.json').write_text('{}')
        for folder in (child, self.root / 'absent'):
            with self.assertRaisesRegex(ValueError, 'Missing module checkout'):
                list(core_modules.sources(folder))

    def test_unpacked_module_has_no_pinned_revision(self):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            (folder / 'zx-package.json').write_text('{}')
            source = folder / 'source.ts'
            source.write_text('export const x = 1;')
            (folder / 'types.d.ts').write_text('declaration')
            self.assertEqual(dict(core_modules.sources(folder)), {source: source.read_text()})
            with self.assertRaisesRegex(ValueError, 'Missing module checkout'):
                list(core_modules.sources(folder, 'HEAD'))

    def test_broken_git_directory_does_not_scan_untracked_files(self):
        child = self.root / 'broken'
        (child / '.git').mkdir(parents=True)
        (child / 'source.ts').write_text('untracked')
        with self.assertRaises(subprocess.CalledProcessError):
            list(core_modules.sources(child))


if __name__ == '__main__':
    unittest.main()
