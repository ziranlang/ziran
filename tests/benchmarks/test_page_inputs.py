"""Check capture rejection without running a timing suite."""
import os
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from love.toolchain import windows_tools
from page_inputs import changes, files, linked_inputs, windows_inputs


class InputChecks(unittest.TestCase):
    def setUp(self):
        self.before = dict(suite='love', target='linux', host='omega',
                           files={'app': 'a', 'sdk': 'b', 'harness': 'c'})

    def test_ignore_only_deployment_cache(self):
        with TemporaryDirectory() as directory:
            app = Path(directory) / 'waozi/breeze'
            for name in ['.wrangler/cache/pages.json', '.wrangler/tmp/pages/worker.mjs',
                         'wrangler.toml', 'cache/app.tsx']:
                (app / name).parent.mkdir(parents=True, exist_ok=True)
                (app / name).touch()
            self.assertEqual(set(files(app)), {app / 'wrangler.toml', app / 'cache/app.tsx'})

    def test_resolve_app_links(self):
        with TemporaryDirectory() as directory:
            root = Path(directory) / 'ziran/ziran'
            app = Path(directory) / 'waozi/diary'
            app.mkdir(parents=True)
            (root / 'modules/ui').mkdir(parents=True)
            (app.parent / 'entity').mkdir()
            links = app / 'ziran.local.toml'
            links.write_text('[links]\n"waozi/entity" = "../entity"\n'
                             f'"ziran/ui" = "{root.as_posix()}/modules/ui"\n')
            self.assertEqual(list(linked_inputs('../../waozi/diary', root)),
                             ['../../waozi/entity', 'modules/ui'])
            links.write_text('[links]\n"ziran/ui" = "../entity"\n')
            with self.assertRaisesRegex(ValueError, 'outside the canonical checkout'):
                list(linked_inputs('../../waozi/diary', root))

    def test_only_input_bytes_matter_on_same_host(self):
        after = dict(self.before, revisions={'root': 'another commit'}, load=[1, 2, 3])
        self.assertEqual(changes(self.before, after), [])

    @unittest.skipIf(os.name == 'nt', 'Requires a non-Windows host')
    def test_windows_capture_requires_windows(self):
        with self.assertRaisesRegex(ValueError, 'Windows host'):
            windows_inputs()

    def test_windows_build_checks_each_driver_tool(self):
        keys = ('ZIRAN_CLANG', 'ZIRAN_WINDOWS_CC', 'ZIRAN_WINDOWS_PKG_CONFIG')
        env = dict.fromkeys(keys, sys.executable)
        self.assertEqual(windows_tools(env), dict.fromkeys(keys, Path(sys.executable).absolute()))
        for key in keys:
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, key):
                windows_tools({**env, key: ''})

    def test_windows_and_wine_are_separate(self):
        native = dict(self.before, target='windows', load=None)
        with self.assertRaisesRegex(ValueError, 'target'):
            changes(native, dict(native, target='wine'))
        rebuilt = dict(native, files={**native['files'], 'toolchain/ZIRAN_WINDOWS_CC': 'd'})
        self.assertEqual(changes(native, rebuilt), ['toolchain/ZIRAN_WINDOWS_CC'])

    def test_detect_new_removed_and_changed_inputs(self):
        after = dict(self.before, files={'sdk': 'd', 'added': 'e', 'harness': 'c'})
        self.assertEqual(changes(self.before, after), ['added', 'app', 'sdk'])

    def test_reject_unrelated_and_empty_manifests(self):
        for key, value in [('suite', 'cui'), ('host', 'alpha'), ('target', 'wine'), ('files', {})]:
            with self.subTest(key=key), self.assertRaises(ValueError):
                changes(self.before, dict(self.before, **{key: value}))


if __name__ == '__main__':
    unittest.main()
