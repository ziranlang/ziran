"""Exercise committed trees in isolated, local Git repositories."""

from hashlib import sha256
import json
from os.path import normpath
from pathlib import Path
import runpy
import sys
import tempfile
import unittest
from unittest.mock import patch
from test_sources import GraphicalSources
from test_ui_headers import ModuleHeaders
from test_sdk_modules import ModuleInstall

ROOT = Path(__file__).resolve().parents[2]
layout = runpy.run_path(ROOT / 'tools/check-repository-layout.py')
git = layout['git']
audit = layout['audit']


class RuntimeDependencies(unittest.TestCase):
    def test_standalone_math_matches_sdk(self):
        runtime = git(ROOT, 'rev-parse', 'HEAD:zx-runtime').strip()
        math = layout['sdk_modules'].committed(ROOT)['math']
        lock = json.loads(git(ROOT / 'zx-runtime', 'show', runtime + ':dependencies.json'))['math']
        for path, expected in lock['files'].items():
            with self.subTest(header=path):
                data = git(ROOT / 'modules/math', 'cat-file', 'blob', math + ':' + path)
                self.assertEqual(sha256(data.encode('utf-8', 'surrogateescape')).hexdigest(), expected,
                                 f"Refresh zx-runtime/dependencies.json from modules/math at {math}")


class WebReader(unittest.TestCase):
    def test_reader_was_made_from_the_committed_sources(self):
        """An outdated reader stops the package workflow, which cannot build a new one."""
        record = json.loads(git(ROOT, 'show', 'HEAD:tools/web/zx-reader.json'))
        sources = {normpath(path): digest for path, digest in record['sources'].items()}
        # A clean SDK link can point at an edited runtime checkout. Compare
        # the committed link and its pinned blob, independent of local edits.
        sdk = layout['tree'](ROOT, 'HEAD')
        pins = {name: oid for name, (mode, oid) in sdk.items() if mode == '160000'}
        pins.update({'modules/' + name: oid for name, oid in layout['sdk_modules'].committed(ROOT).items()})
        trees = {'': sdk}
        outdated = []
        for name, expected in sources.items():
            path = name
            for _ in range(40):
                mount = next((prefix for prefix in pins if path.startswith(prefix + '/')), '')
                if mount not in trees:
                    trees[mount] = layout['tree'](ROOT / mount, pins[mount])
                mode, oid = trees[mount][path.removeprefix(mount + '/')]
                text = git(ROOT / mount, 'cat-file', 'blob', oid)
                if mode != '120000':
                    break
                path = normpath(Path(path).parent / text)
            else:
                self.fail(f'Too many symbolic links in {name}')
            data = text.replace('\r\n', '\n').encode('utf-8', 'surrogateescape')
            if sha256(data).hexdigest() != expected:
                outdated.append(name)
        self.assertEqual(outdated, [], 'Run node tools/web/reader.mjs --write and commit tools/web')


class CoveragePins(unittest.TestCase):
    def test_provider_sources(self):
        sys.path.insert(0, str(ROOT / 'scripts'))
        try:
            from site_coverage import capture_inputs
            from coverage_validation import javascript_source_matches, native_source_matches
        finally:
            sys.path.pop(0)
        sources = {'src/ui/graphical.mk': 'ziran-ui', 'src/platform/x11/gpu.c': 'ziran-platform',
                   'src/platform/posix/host.c': 'zx-runner', 'src/platform/posix/image.h': 'zx-runtime'}
        snapshot = capture_inputs('providers', sources)
        for item in snapshot['inputs']:
            with self.subTest(path=item['path']):
                self.assertTrue(item['tracked'])
                self.assertFalse(item['modified'])
                self.assertIn('/' + sources[item['path']] + '/src/commit/', item['source_url'])
                check = native_source_matches if '/x11/' in item['path'] else javascript_source_matches
                self.assertTrue(check(snapshot['commit'], item))
                self.assertFalse(check(snapshot['commit'], dict(item, sha256='0' * 64)))


def initialize(path):
    path.mkdir(parents=True, exist_ok=True)
    git(path, 'init', '-q', '-b', 'master')
    git(path, 'config', 'user.name', 'Layout fixture')
    git(path, 'config', 'user.email', 'fixture@example.org')
    git(path, 'config', 'commit.gpgsign', 'false')


class Layout(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        initialize(self.root)
        config = []
        docs = []
        for path, owner in {**layout['INFRA'], 'modules/sample': 'sample'}.items():
            mount = self.root / path
            initialize(mount)
            (mount / 'file').write_text('data')
            (mount / 'alias').symlink_to('file')
            git(mount, 'add', 'file', 'alias')
            git(mount, 'commit', '-qm', 'pin')
            pin = git(mount, 'rev-parse', 'HEAD').strip()
            git(self.root, 'update-index', '--add', '--cacheinfo', f'160000,{pin},{path}')
            url = layout['BASE'] + owner
            config.append(f'[submodule "{path}"]\n path = {path}\n url = {url}.git\n')
            docs.append(f'| `{path}` | [ziran/{owner}]({url}) |\n')
        (self.root / '.gitmodules').write_text(''.join(config))
        (self.root / 'modules/repositories.md').write_text(''.join(docs))
        self.catalog = self.root / 'modules/catalog.json'
        self.catalog.write_text('{"service":["sample"]}')
        self.link = self.root / 'src/link'
        self.link.symlink_to('../modules/sample/alias')
        git(self.root, 'add', '.gitmodules', 'modules/catalog.json', 'modules/repositories.md', 'src/link')
        git(self.root, 'commit', '-qm', 'sdk')

    def reject(self, message):
        git(self.root, 'commit', '-qm', 'bad tree')
        with self.assertRaisesRegex(ValueError, message):
            audit(self.root, 'HEAD')
        self.assertEqual(audit(self.root, 'HEAD^'), (9, 1, 3))

    def test_react_directory_retains_sources_and_live_image_bindings(self):
        inputs = runpy.run_path(ROOT / 'scripts/site_coverage.py')['directory_inputs']
        mount = self.root / 'modules/react'
        initialize(mount)
        for name in ('tracked.zx.h', 'removed.zx.d.ts', 'live.zx.lua'):
            (mount / name).write_text('// Generated from the ZX01 image descriptor table.\n')
        git(mount, 'add', 'tracked.zx.h')
        (mount / 'live.zx').touch()
        (mount / 'source.zx.h').write_text('int value;\n')
        paths = {Path(p).name for p in inputs(self.root, 'modules/react')}
        self.assertEqual(paths, {'tracked.zx.h', 'live.zx.lua', 'live.zx', 'source.zx.h'})

    def test_capture_requires_only_referenced_nested_checkouts(self):
        capture = runpy.run_path(ROOT / 'scripts/site_coverage.py')['capture_inputs']
        mount = self.root / 'modules/sample'
        git(mount, 'remote', 'add', 'origin', layout['BASE'] + 'sample.git')
        pin = git(mount, 'rev-parse', 'HEAD').strip()
        git(mount, 'update-index', '--add', '--cacheinfo', f'160000,{pin},deps/optional')
        git(mount, 'commit', '-qm', 'optional dependency')
        git(self.root, 'add', 'modules/sample')
        git(self.root, 'commit', '-qm', 'pin module')
        with patch.dict(capture.__globals__, ROOT=self.root):
            item, = capture('sample', ['modules/sample/file'])['inputs']
            self.assertFalse(item['modified'])
            with self.assertRaisesRegex(ValueError, 'Missing coverage repository'):
                capture('sample', ['modules/sample/deps/optional/file'])

    def test_capture_uses_sdk_module_pin(self):
        coverage = runpy.run_path(ROOT / 'scripts/site_coverage.py')
        capture = coverage['capture_inputs']
        mount = self.root / 'modules/sample'
        git(mount, 'remote', 'add', 'origin', layout['BASE'] + 'sample.git')
        pin = git(mount, 'rev-parse', 'HEAD').strip()
        (mount / 'file').write_text('new checkout')
        (mount / 'extra').write_text('new file')
        git(mount, 'add', 'file', 'extra')
        git(mount, 'commit', '-qm', 'ahead of SDK')
        with patch.dict(capture.__globals__, ROOT=self.root):
            extra, changed = capture('sample', ['modules/sample/file', 'modules/sample/extra'])['inputs']
            self.assertFalse(extra['tracked'])
            self.assertTrue(changed['tracked'])
            for item in (extra, changed):
                self.assertTrue(item['modified'])
                self.assertNotIn('source_url', item)
            (mount / 'file').write_text('data')
            restored, = capture('sample', ['modules/sample/file'])['inputs']
            self.assertFalse(restored['modified'])
            self.assertEqual(restored['source_url'], layout['BASE'] + 'sample/src/commit/' + pin + '/file')

    def test_checkout_changes_do_not_change_pin(self):
        self.assertEqual(audit(self.root, 'HEAD'), (9, 1, 3))
        mount = self.root / 'modules/sample'
        git(mount, 'rm', 'file')
        git(mount, 'commit', '-qm', 'changed checkout')
        self.catalog.write_text('{}')
        git(self.root, 'add', 'modules/catalog.json', 'modules/sample')
        self.assertEqual(audit(self.root, 'HEAD'), (9, 1, 3))

    def test_nested_frontend_pins(self):
        compiler = self.root / 'src/compiler'
        repositories = self.root / 'modules/repositories.md'
        with (compiler / '.gitmodules').open('w') as config, repositories.open('a') as docs:
            for name in layout['FRONTENDS']:
                path = f'frontends/{name}'
                mount = compiler / path
                initialize(mount)
                (mount / 'file').symlink_to('../../file')
                git(mount, 'add', 'file')
                git(mount, 'commit', '-qm', 'frontend')
                pin = git(mount, 'rev-parse', 'HEAD').strip()
                git(compiler, 'update-index', '--add', '--cacheinfo', f'160000,{pin},{path}')
                owner = f'ziran-compiler-{name}'
                url = layout['BASE'] + owner
                config.write(f'[submodule "{path}"]\n path = {path}\n url = {url}.git\n')
                docs.write(f'| `src/compiler/{path}` | [ziran/{owner}]({url}) |\n')
        git(compiler, 'add', '.gitmodules')
        git(compiler, 'commit', '-qm', 'split')
        self.link.unlink()
        self.link.symlink_to('compiler/frontends/go/file')
        git(self.root, 'add', 'src/compiler', 'src/link', 'modules/repositories.md')
        git(self.root, 'commit', '-qm', 'pin split compiler')
        git(compiler, 'update-index', '--cacheinfo', '160000,' + '1' * 40 + ',frontends/go')
        git(compiler, 'commit', '-qm', 'missing object')
        self.assertEqual(audit(self.root, 'HEAD^'), (9, 1, 3))
        self.assertEqual(audit(self.root, 'HEAD'), (17, 1, 3))
        git(self.root, 'add', 'src/compiler')
        git(self.root, 'commit', '-qm', 'broken pin')
        with self.assertRaisesRegex(ValueError, 'frontends/go.*missing object'):
            audit(self.root, 'HEAD')

    def test_sdk_lock_owns_module_sources(self):
        pin = git(self.root / 'modules/sample', 'rev-parse', 'HEAD').strip()
        lock = self.root / 'modules/versions.json'
        lock.write_text(json.dumps({'sample': pin}))
        git(self.root, 'config', '-f', '.gitmodules', '--remove-section', 'submodule.modules/sample')
        git(self.root, 'add', '.gitmodules', 'modules/versions.json')
        with self.assertRaisesRegex(ValueError, 'both module gitlinks'):
            audit(self.root, git(self.root, 'write-tree').strip())
        git(self.root, 'update-index', '--force-remove', 'modules/sample')
        git(self.root, 'commit', '-qm', 'use SDK module versions')
        self.assertEqual(audit(self.root, 'HEAD'), (9, 1, 3))
        lock.write_text(json.dumps({'sample': '1' * 40}))
        git(self.root, 'add', 'modules/versions.json')
        self.reject('modules/sample.*missing object')

    def test_coverage_source_uses_recorded_commit(self):
        mount = self.root / 'tests/coverage'
        initialize(mount)
        git(mount, 'remote', 'add', 'origin', layout['BASE'] + 'coverage.git')
        source = mount / 'run.ts'
        source.write_text('tested')
        git(mount, 'add', 'run.ts')
        git(mount, 'commit', '-qm', 'suite')
        pin = git(mount, 'rev-parse', 'HEAD').strip()
        git(self.root, 'update-index', '--add', '--cacheinfo', '160000,' + pin + ',tests/coverage')
        git(self.root, 'commit', '-qm', 'record test suite')
        capture = runpy.run_path(ROOT / 'scripts/site_coverage.py')['capture_inputs']
        with patch.dict(capture.__globals__, ROOT=self.root):
            item, = capture('test', ['tests/coverage/run.ts'])['inputs']
            self.assertEqual(item['source_url'], layout['BASE'] + 'coverage/src/commit/' + pin + '/run.ts')
            source.write_text('draft')
            item, = capture('test', ['tests/coverage/run.ts'])['inputs']
            self.assertTrue(item['modified'])
            self.assertNotIn('source_url', item)

    def test_missing_ui_pin(self):
        git(self.root, 'update-index', '--force-remove', 'src/ui')
        self.reject('src/ui.*missing gitlink')

    def test_platform_link_crosses_into_the_pinned_runner(self):
        mount = self.root / 'src/platform'
        link = mount / 'alias'
        link.unlink()
        link.symlink_to('../../zx-runner/file')
        git(mount, 'commit', '-qm', 'runner link', '--', 'alias')
        git(self.root, 'add', 'src/platform')
        git(self.root, 'commit', '-qm', 'platform')
        self.assertEqual(audit(self.root, 'HEAD'), (9, 1, 3))
        link.unlink()
        link.symlink_to('../../zx-runner/missing')
        git(mount, 'commit', '-qm', 'broken runner link', '--', 'alias')
        git(self.root, 'add', 'src/platform')
        self.reject('src/platform/alias.*dangling')

    def test_missing_website_pin(self):
        git(self.root, 'update-index', '--force-remove', 'website')
        self.reject('website.*missing gitlink')

    def test_missing_runner_pin(self):
        git(self.root, 'update-index', '--force-remove', 'zx-runner')
        self.reject('zx-runner.*missing gitlink')

    def test_unclassified_module(self):
        folder = self.root / 'modules/unlisted'
        folder.mkdir()
        (folder / 'source.c').write_text('')
        git(self.root, 'add', 'modules/unlisted')
        self.reject('unclassified module path')

    def test_missing_object(self):
        git(self.root, 'update-index', '--cacheinfo', '160000,' + '1' * 40 + ',modules/sample')
        self.reject('missing object')

    def test_missing_catalog_key(self):
        self.catalog.write_text('{}')
        git(self.root, 'add', 'modules/catalog.json')
        self.reject('missing catalog key')

    def test_duplicate_owner(self):
        self.catalog.write_text('{"service":["sample"],"component":["sample"]}')
        git(self.root, 'add', 'modules/catalog.json')
        self.reject('duplicate ownership')

    def test_url(self):
        git(self.root, 'config', '-f', '.gitmodules', 'submodule.modules/sample.url', 'wrong')
        git(self.root, 'add', '.gitmodules')
        self.reject('URL mismatch')

    def test_map(self):
        (self.root / 'modules/repositories.md').write_text('')
        git(self.root, 'add', 'modules/repositories.md')
        self.reject('stale modules/repositories')

    def bad_link(self, target, error):
        self.link.unlink()
        self.link.symlink_to(target)
        git(self.root, 'add', 'src/link')
        self.reject(error)

    def test_cycle(self):
        self.bad_link('link', 'cycle')

    def test_traversal(self):
        self.bad_link('../../outside', 'escapes')

    def test_dangling(self):
        self.bad_link('../modules/sample/missing', 'dangling target modules/sample/missing')

    def test_absolute(self):
        self.bad_link('/file', 'absolute')


class Parser(unittest.TestCase):
    def test_duplicate_path(self):
        with self.assertRaisesRegex(ValueError, 'duplicate ownership'):
            layout['configuration'](''.join(f'submodule.{n}.path\na\0submodule.{n}.url\nb\0' for n in '12'))


if __name__ == '__main__':
    unittest.main()
