"""Regression tests for the libGDX compiler and runtime dependency boundary."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

if __package__:
    from . import site_coverage as site
else:
    import site_coverage as site


class LibgdxSources(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.enterContext(patch.object(site, 'ROOT', self.root))
        for name in ('javascript', 'lua', 'pcre2'):
            self.package(name)
        self.package('gdx', 'middle')
        self.package('middle', 'bytes')
        self.package('bytes', 'gdx')

    def write(self, name, text='input'):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        return path

    def package(self, name, *dependencies):
        self.write(f'modules/{name}/zx-package.json', json.dumps({
            'dependencies': {'ziran/' + dep: 'version' for dep in dependencies}}))

    def test_runtime_files_and_unrelated_changes(self):
        required = {'modules/bytes/base64.h', 'modules/bytes/encoding.c', 'modules/lua/module.lua',
                    'modules/gdx/fixture.c.d.ts', 'modules/other/java.bindings', 'modules/other/java.types', 'src/app.h',
                    'src/compiler/frontends/java/library/java/util/List.java',
                    'modules/pcre2/src/pcre2_compile.c', 'src/platform/image.h', 'src/accessibility.c',
                    'modules/raster/png_core.h', 'modules/zip/codecs.c', 'modules/zip/archive.h',
                    'modules/pcre2/src/config.h.generic', 'modules/pcre2/src/pcre2.h.generic',
                    'modules/pcre2/src/pcre2_chartables.c.dist',
                    'src/compiler/frontends/c99/include/stdint.h', 'src/platform/web/native.ts',
                    'src/platform/posix/process.c', 'src/zx/run.c', 'src/ui/html/library/source.js',
                    'tests/coverage/libgdx/cases.py', 'tools/web/target.ts'}
        for file in required:
            self.write(file)
        original = site.libgdx_runtime_sources()
        self.assertTrue(required <= original)
        self.assertIn('modules/middle/zx-package.json', original)
        for file in ('modules/bytes/CHANGELOG.md', 'modules/bytes/.gitea/avatar.png',
                     'modules/bytes/tests/base64.c', 'modules/bytes/build/binary',
                     'src/compiler/tests/control.c', 'modules/other/private.c', 'modules/zip/tests/example.c',
                     'modules/pcre2/testdata/example.c', 'modules/pcre2/src/notes.txt'):
            self.write(file)
        self.assertEqual(original, site.libgdx_runtime_sources())
        file = 'modules/bytes/new-file.c'
        added = self.write(file)
        self.assertEqual(original | {file}, site.libgdx_runtime_sources())
        added.unlink()
        self.assertEqual(original, site.libgdx_runtime_sources())

    def test_compiler_inputs_and_capture(self):
        build = {'src/compiler/driver/main.c', 'modules/asm/arm32.inc'}
        self.write('src/compiler/tests/unrelated.c')
        with patch.object(site, 'compiler_sources', return_value=build) as compiler, \
                patch.object(site, 'capture_inputs', side_effect=lambda name, paths: paths):
            captured = site.capture('libgdx')
        compiler.assert_called_once_with('java')
        runtime = site.libgdx_runtime_sources()
        self.assertFalse(runtime & build)
        self.assertTrue((runtime | build | {'scripts/site_coverage.py', 'Makefile', 'zx-runtime/portable.mk'}) <= captured)
        self.assertNotIn('src/compiler/tests/unrelated.c', captured)

    def test_browser_header_candidates_and_optional_config(self):
        with patch.object(site, 'compiler_sources', return_value=set()):
            before = site.libgdx_sources()
            self.assertNotIn('ziran.toml', before)
            headers = {'src/compiler/tests/control.h', 'src/nested/new.inc', 'src/test.def',
                       'src/compiler/frontends/test/frontend.mk'}
            files = [self.write(name) for name in headers]
            self.write('src/compiler/tests/control.c')
            self.write('src/compiler/build/generated.inc')
            config = self.write('ziran.toml')
            self.assertEqual(before | headers | {'ziran.toml'}, site.libgdx_sources())
            for file in files + [config]:
                file.unlink()
            self.assertEqual(before, site.libgdx_sources())

    def test_manifest_changes_and_missing_dependencies(self):
        self.package('gdx', 'new')
        with self.assertRaises(FileNotFoundError):
            site.libgdx_runtime_sources()
        self.package('new')
        updated = site.libgdx_runtime_sources()
        self.assertIn('modules/new/zx-package.json', updated)
        self.assertNotIn('modules/middle/zx-package.json', updated)
        self.package('new', '../bad')
        with self.assertRaises(ValueError):
            site.libgdx_runtime_sources()


if __name__ == '__main__':
    unittest.main()
