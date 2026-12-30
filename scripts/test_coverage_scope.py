"""Regression tests for independent local coverage diagnostics."""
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


if __name__ == '__main__':
    unittest.main()
