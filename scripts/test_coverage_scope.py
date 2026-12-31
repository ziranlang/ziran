"""Regression tests for independent local coverage diagnostics."""
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

if __package__:
    from . import coverage_scope as scope
else:
    import coverage_scope as scope


def snapshot(*files, commit='a'):
    return dict(suite='css', commit=commit,
                inputs=[dict(path=p, sha256=d) for p, d in files])


class CoverageScope(unittest.TestCase):
    def test_javascript_separates_build_inputs_after_resolving_all_consumers(self):
        site = scope.site
        asm = 'modules/asm/portable_mapping.inc'
        shared = 'modules/bytes/shared.h'
        package = 'modules/javascript/number.c'
        header = 'modules/crypto/sha256.h'
        compiler = {asm, shared, package, header, 'src/compiler/core.c'}
        with patch.object(site, 'javascript_inputs', return_value=(compiler, {shared})), \
                patch.object(site, 'directory_inputs', return_value=set()), \
                patch.object(site, 'package_sources', return_value={package}), \
                patch.object(site, 'capture_inputs', side_effect=lambda name, paths: {'inputs': paths}):
            result = site.capture('javascript')
        self.assertTrue(compiler <= result['inputs'])
        self.assertEqual(result['compiler_modules'], [asm])

    def test_typescript_keeps_shared_runtime_headers_in_the_staged_inputs(self):
        site = scope.site
        arm = 'modules/asm/arm32.inc'
        shared = 'modules/bytes/shared.h'
        provider = 'modules/process/inet-host.h'
        library = 'modules/javascript/operands.c'
        compiler = {arm, shared, library, 'src/compiler/core.c'}
        with patch.object(site, 'compiler_sources', return_value=compiler), \
                patch.object(site, 'runner_inputs', return_value={shared, provider}) as runtime, \
                patch.object(site, 'directory_inputs', return_value=set()), \
                patch.object(site, 'package_sources', return_value={library}), \
                patch.object(site, 'capture_inputs', side_effect=lambda name, paths: {'inputs': paths}):
            result = site.capture('typescript')
        runtime.assert_called_once_with(python=False)
        self.assertTrue(compiler | {provider} <= result['inputs'])
        self.assertEqual(result['compiler_modules'], [arm])

    def test_python_tracks_native_provider_headers_and_keeps_build_inputs(self):
        site = scope.site
        arm = 'modules/asm/arm32.inc'
        common = 'modules/bytes/shared.h'
        provider = 'modules/process/inet-host.h'
        library = 'modules/python/dictionary.c'
        compiler = {arm, common, library, 'src/compiler/parser.c'}
        with patch.object(site, 'compiler_sources', return_value=compiler), \
                patch.object(site, 'runner_inputs', return_value={common, provider}) as runtime, \
                patch.object(site, 'directory_inputs', return_value=set()), \
                patch.object(site, 'python_library_sources', return_value={library}), \
                patch.object(site, 'capture_inputs', side_effect=lambda name, paths: {'inputs': paths}):
            result = site.capture('python')
        runtime.assert_called_once_with(python=True)
        self.assertTrue(compiler | {provider} <= result['inputs'])
        self.assertEqual(result['compiler_modules'], [arm])

    def test_python_imports_sdk_headers_without_importing_host_includes(self):
        site = scope.site
        with tempfile.TemporaryDirectory() as folder, patch.object(site, 'ROOT', Path(folder)):
            for name in ('python', 'asm', 'time'):
                dest = site.ROOT / 'modules' / name / 'zx-package.json'
                dest.parent.mkdir(parents=True)
                dest.write_text('{}')
            host = 'src/compiler/semantics/modules.c'
            sdk = 'src/compiler/frontends/c99/include/time.h'
            for path in (host, sdk):
                (site.ROOT / path).parent.mkdir(parents=True)
            (site.ROOT / host).write_text('#include "../../../modules/asm/host.h"\n"python/values.c"')
            (site.ROOT / sdk).write_text('#include "../../../../../modules/time/clock.h"')
            with patch.object(site, 'package_sources', side_effect=site.package_names):
                packages = set(site.python_library_sources([host, sdk], sdk_headers_only=True))
            self.assertEqual(packages, {'python', 'time'})

    def manifest(self):
        capture = snapshot(('modules/a/a.c', '1' * 64), commit='b' * 40)
        capture['inputs'][0].update(tracked=True, modified=True)
        return dict(capture=capture, additional={'modules/b/io.c': '2' * 64},
                    observation={'modules/asm/arm32.inc': '3' * 64, 'modules/a/a.c': '1' * 64})

    def test_stage_file_and_directory_membership(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(scope.site, 'capture') as live, \
                patch.object(scope.sys, 'stdout', new_callable=io.StringIO) as output:
            path = Path(tmp) / 'manifest.json'
            path.write_text(json.dumps(self.manifest()))
            with patch.object(scope.sys, 'argv', ['coverage_scope.py', 'impact', '--manifest', str(path),
                                                 'modules/a', 'modules/asm/arm32.inc', 'modules/as', 'modules/b']):
                scope.main()
            live.assert_not_called()
            self.assertIn('modules/a: capture, observation\n', output.getvalue())
            self.assertIn('modified or untracked at capture: modules/a/a.c', output.getvalue())
            self.assertIn('modules/as: no recorded overlap', output.getvalue())
            self.assertIn('modules/asm/arm32.inc: observation', output.getvalue())
            self.assertIn('modules/b: additional', output.getvalue())
            path.write_text(json.dumps(self.manifest()['capture']))
            self.assertEqual(scope.read_manifest(path)[1], {'capture': {'modules/a/a.c': '1' * 64}})

    def test_runtime_inputs_already_in_capture(self):
        manifest = self.manifest()
        manifest['capture']['suite'] = 'libgdx'
        manifest['additional'] = {}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'manifest.json'
            path.write_text(json.dumps(manifest))
            _, groups = scope.read_manifest(path)
            self.assertEqual(groups['additional'], {})
            self.assertEqual(groups['observation'], manifest['observation'])
            self.assertEqual(groups['capture'], {'modules/a/a.c': '1' * 64})

    def test_reject_incomplete_or_ambiguous_scope(self):
        valid = self.manifest()
        bad = [dict(capture=valid['capture']), dict(valid, observation={}),
               dict(capture=valid['capture'], observation=valid['observation']),
               dict(valid, additional=[]), dict(valid, additional=None),
               dict(valid, observation={'../outside': 'a' * 64}),
               dict(valid, observation={'modules/a/a.c': 'b' * 64}),
               dict(valid, observation={'modules/b/io.c': 'invalid'}),
               dict(valid['capture'], inputs=valid['capture']['inputs'] * 2),
               dict(valid['capture'], inputs=[dict(path='a', sha256='0' * 64)])]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'manifest.json'
            for text in [json.dumps(value) for value in bad] + ['{"x":0,"x":1}', '{']:
                with self.subTest(text=text), self.assertRaises(ValueError):
                    path.write_text(text)
                    scope.read_manifest(path)

    def test_directory_boundaries(self):
        css = snapshot(('src/ui/css/style.c', 'a'))
        self.assertEqual(scope.overlaps(css, ['src/ui/c', 'src/ui/css', 'modules/gdx']), ['src/ui/css'])

    def test_add_remove_and_edit(self):
        before = snapshot(('a', '1'), ('b', '2'))
        after = snapshot(('b', '3'), ('c', '1'))
        self.assertEqual(scope.changes(before, after), ['a', 'b', 'c'])

    def test_incomplete_capture(self):
        for invalid in (snapshot(), snapshot(('a', '1'), ('a', '2'))):
            with self.assertRaises(ValueError):
                scope.inputs(invalid)

    def test_unrelated_commit_and_input_drift(self):
        def write_report(command, **kwargs):
            Path(command[-1]).write_text('original report')

        before = snapshot(('style.c', '1'))
        for digest in ('1', '2'):
            after = snapshot(('style.c', digest), commit='b')
            with tempfile.TemporaryDirectory() as tmp, \
                    patch.object(scope.site, 'capture', side_effect=[before, after]), \
                    patch.object(subprocess, 'run', side_effect=write_report):
                output = Path(tmp) / 'result'
                if digest == '1':
                    scope.measure('css', output)
                    self.assertEqual((output / 'diagnostic.json').read_text(), 'original report')
                else:
                    with self.assertRaisesRegex(ValueError, 'style.c'):
                        scope.measure('css', output)
                    self.assertFalse((output / 'diagnostic.json').exists())
                self.assertTrue((output / 'after.json').exists())

    def test_failed_runner_is_not_retried(self):
        with tempfile.TemporaryDirectory() as tmp, \
                patch.object(scope.site, 'capture', return_value=snapshot(('a', '1'))), \
                patch.object(subprocess, 'run', side_effect=subprocess.CalledProcessError(1, 'node')) as run:
            with self.assertRaises(subprocess.CalledProcessError):
                scope.measure('css', Path(tmp) / 'result')
            run.assert_called_once()
            self.assertTrue((Path(tmp) / 'result/after.json').exists())
            self.assertFalse((Path(tmp) / 'result/diagnostic.json').exists())

    def test_failed_run_preserves_report_and_input_drift(self):
        def fail(command, **kwargs):
            Path(command[-1]).write_text('partial')
            raise subprocess.CalledProcessError(7, command)

        with tempfile.TemporaryDirectory() as tmp, \
                patch.object(scope.site, 'capture', side_effect=[snapshot(('a', '1')), snapshot(('a', '2'))]), \
                patch.object(subprocess, 'run', side_effect=fail), patch.object(scope.sys, 'stderr') as stderr:
            output = Path(tmp) / 'result'
            with self.assertRaises(subprocess.CalledProcessError) as caught:
                scope.measure('css', output)
            self.assertEqual(caught.exception.returncode, 7)
            self.assertEqual((output / 'unverified.json').read_text(), 'partial')
            self.assertFalse((output / 'diagnostic.json').exists())
            stderr.write.assert_any_call('css inputs changed: a')

    def test_full_javascript(self):
        with tempfile.TemporaryDirectory() as tmp, \
                patch.object(scope.site, 'capture', return_value=dict(snapshot(('a', '1')), suite='javascript')), \
                patch.object(subprocess, 'run', side_effect=subprocess.CalledProcessError(1, 'node')) as run:
            output = Path(tmp) / 'result'
            with self.assertRaisesRegex(ValueError, 'only for JavaScript'):
                scope.measure('html', output, full=True)
            self.assertFalse(output.exists())
            with self.assertRaises(subprocess.CalledProcessError):
                scope.measure('javascript', output, full=True)
            self.assertEqual(run.call_args.args[0][3:7], ['--limit', '4294967295', '--seed', '262'])


if __name__ == '__main__':
    unittest.main()
