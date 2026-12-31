"""Ensure image queue checks use the media library and versioned window exports."""

import unittest

import ndk_api28_reference as api28
import ndk_imagereader as probe
import ndk_imagereader_reference as ref
import ndk_targets as targets


class ImageReader(unittest.TestCase):
    def test_libraries_and_helper(self):
        self.assertEqual(len(probe.groups()), 28)
        self.assertEqual(probe.LIBRARIES.keys(), probe.groups().keys())
        for name, library in probe.LIBRARIES.items():
            expected = 'libnativewindow.so' if name.startswith('ANativeWindow_') else 'libmediandk.so'
            self.assertEqual(library, expected, name)
        # The buffer description is a helper call and earns no credit here.
        self.assertEqual(ref.BINDINGS.keys() - probe.groups().keys(), {'AHardwareBuffer_describe'})

    def test_library_paths(self):
        for abi in ref.STUBS:
            text = ref.device_program(abi)
            self.assertNotIn('libandroid.so', text)
            for name in ref.BINDINGS:
                self.assertEqual(text.count(f'dladdr((const void *)&{name}, &info)'), 1)
        self.assertEqual(ref.device_program(), api28.device_program(targets.ARM, probe.program(), ref.BINDINGS))

    def test_media_exports_are_unversioned(self):
        names = [name for name, lib in ref.BINDINGS.items() if lib == 'libmediandk.so']
        api28.check_exports(targets.ARM, 'libmediandk.so', ref.BINDINGS, '\n'.join(names))
        with self.assertRaisesRegex(ValueError, names[0]):
            api28.check_exports(targets.ARM, 'libmediandk.so', ref.BINDINGS, '\n'.join(names[1:]))

    def test_failed_or_incomplete_frames(self):
        rows = [name + ' 1' * len(cases) for name, cases in probe.groups().items()]
        total = sum(map(len, probe.groups().values()))
        self.assertEqual(ref.validate('\n'.join(rows)), total)
        with self.assertRaises(ValueError):
            ref.validate('\n'.join(rows[:-1]))
        index = list(probe.groups()).index('AImage_getPlaneData')
        rows[index] = rows[index].replace(' 1', ' 0', 1)
        with self.assertRaisesRegex(ValueError, 'all logical pixels'):
            ref.validate('\n'.join(rows))
        print(total)


if __name__ == '__main__':
    unittest.main()
