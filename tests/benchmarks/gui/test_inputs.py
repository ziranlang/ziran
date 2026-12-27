"""Check GUI capture isolation and fingerprints without starting a display."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from run import check_build_inputs, launch_inputs, workspace


class CaptureTest(unittest.TestCase):
    def test_keep_only_new_workspace(self):
        with TemporaryDirectory() as tmp:
            output = Path(tmp) / 'run'
            with workspace(output) as folder:
                self.assertEqual(Path(folder), output)
                (output / 'log').write_text('saved')
            with self.assertRaises(FileExistsError):
                with workspace(output):
                    self.fail('Reused an existing workspace')
            self.assertEqual((output / 'log').read_text(), 'saved')
        with workspace(None) as folder:
            self.assertTrue(Path(folder).is_dir())
        self.assertFalse(Path(folder).exists())

    def test_reject_linked_module_edit_before_sampling(self):
        name = 'modules/three/curves.c'
        before = dict(suite='gui', target=None, host='host', files={name: 'a'})
        with TemporaryDirectory() as tmp:
            output = Path(tmp) / 'built.json'
            with self.assertRaisesRegex(ValueError, name):
                check_build_inputs(before, dict(before, files={name: 'b'}), output)
            self.assertEqual(json.loads(output.read_bytes())['changed'], [name])
            check_build_inputs(before, dict(before), Path(tmp) / 'stable.json')

    def test_native_and_web_drift(self):
        with workspace(None) as tmp:
            folder = Path(tmp)
            (folder / 'providers').mkdir()
            (folder / 'web').mkdir()
            provider = folder / 'providers' / 'native.so'
            provider.write_bytes(b'provider')
            page = folder / 'web' / 'app.html'
            page.write_text('page')
            builds = dict(current=dict(returncode=0, package=dict(directory=tmp)),
                          web=dict(returncode=0, directory=str(page.parent), files={page.name: {}}),
                          baseline=dict(returncode=1, reason='build failed'))
            original = launch_inputs(builds)
            self.assertEqual(set(original), {'current', 'web'})
            self.assertIn('providers/native.so', original['current'])
            provider.write_bytes(b'changed')
            self.assertNotEqual(original['current'], launch_inputs(builds)['current'])
            page.write_text('changed')
            self.assertNotEqual(original['web'], launch_inputs(builds)['web'])
            page.unlink()
            with self.assertRaises(FileNotFoundError):
                launch_inputs(builds)


if __name__ == '__main__':
    unittest.main()
