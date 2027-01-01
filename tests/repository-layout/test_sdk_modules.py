"""Exercise SDK installs against small local Git origins without network access."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools/packages'))
import sdk_modules as sdk
from sdk_modules import git


class ModuleInstall(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name).resolve()
        self.modules = self.root / 'modules'
        self.modules.mkdir()
        self.lock = self.root / sdk.LOCK
        base = patch.object(sdk, 'BASE', self.root.as_uri() + '/')
        base.start()
        self.addCleanup(base.stop)
        self.pins = {}
        for name in ('math', 'extra', 'app'):
            origin = self.root / (name + '.git')
            origin.mkdir()
            git(origin, 'init', '-q', '-b', 'master')
            self.pins[name] = self.commit(name, {'ziran/math': self.pins['math']} if name == 'app' else {})
        (self.modules / 'catalog.json').write_text(json.dumps({'core': list(self.pins)}))
        self.lock.write_text(json.dumps(self.pins))

    def commit(self, name, dependencies):
        origin = self.root / (name + '.git')
        data = dict(name='ziran/' + name, dependencies=dependencies)
        (origin / 'zx-package.json').write_text(json.dumps(data))
        git(origin, 'add', 'zx-package.json')
        git(origin, '-c', 'user.name=test', '-c', 'user.email=test@example.org',
            'commit', '-qm', name, '--allow-empty')
        return git(origin, 'rev-parse', 'HEAD')

    def test_selected_offline_then_all_latest_and_restore(self):
        newer = self.commit('extra', {})
        sdk.install(self.root, ['app'])
        self.assertFalse((self.modules / 'extra').exists())
        self.assertEqual(git(self.modules / 'math', 'rev-parse', 'HEAD'), self.pins['math'])
        (self.root / 'math.git').rename(self.root / 'offline')
        sdk.install(self.root, ['app'])
        (self.root / 'offline').rename(self.root / 'math.git')
        sdk.install(self.root, None)
        extra = self.modules / 'extra'
        self.assertEqual(git(extra, 'rev-parse', 'HEAD'), self.pins['extra'])
        sdk.install(self.root, None, update=True)
        self.assertEqual(git(extra, 'rev-parse', 'HEAD'), newer)
        self.assertEqual(json.loads(self.lock.read_text()), {**self.pins, 'extra': newer})
        self.lock.write_text(json.dumps(self.pins))
        sdk.install(self.root, None, history=True)
        self.assertEqual(git(extra, 'rev-parse', 'HEAD'), self.pins['extra'])
        self.assertEqual(git(extra, 'rev-parse', '--is-shallow-repository'), 'false')

    def test_bad_dependency_or_dirty_checkout_does_not_move_another_module(self):
        sdk.install(self.root, None)
        self.commit('extra', {})
        latest = self.commit('math', {})
        with self.assertRaisesRegex(ValueError, 'needs ziran/math'):
            sdk.install(self.root, None, update=True)
        self.commit('app', {'ziran/math': latest})
        draft = self.modules / 'math/zx-package.json'
        draft.write_text('draft')
        with self.assertRaisesRegex(ValueError, 'local changes'):
            sdk.install(self.root, None, update=True)
        self.assertEqual(draft.read_text(), 'draft')
        self.assertEqual(json.loads(self.lock.read_text()), self.pins)
        for name, pin in self.pins.items():
            self.assertEqual(git(self.modules / name, 'rev-parse', 'HEAD'), pin)

    def test_unsafe_paths_and_wrong_origin(self):
        with self.assertRaisesRegex(ValueError, 'unknown modules'):
            sdk.install(self.root, ['../extra'])
        (self.modules / 'extra').symlink_to(self.root / 'extra.git')
        with self.assertRaisesRegex(ValueError, 'symlink'):
            sdk.install(self.root, ['extra'])
        sdk.install(self.root, ['math'])
        git(self.modules / 'math', 'remote', 'set-url', 'origin', 'other')
        with self.assertRaisesRegex(ValueError, 'unexpected origin'):
            sdk.install(self.root, ['math'])


if __name__ == '__main__':
    unittest.main()
