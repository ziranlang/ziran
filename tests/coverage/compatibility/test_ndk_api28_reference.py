"""Reject mismatched API 28 exports and incomplete library fingerprints."""

import unittest

import ndk_api28_reference as api28
import ndk_hardwarebuffer_reference as buffers
import ndk_nnapi_reference as neural
import ndk_sharedmem_reference as sharedmem
import ndk_targets as targets


class Api28Reference(unittest.TestCase):
    def test_default_export_and_library(self):
        for ref in (buffers, neural):
            for library in set(ref.BINDINGS.values()):
                names = [api28.symbol(name, lib, '@@') for name, lib in ref.BINDINGS.items() if lib == library]
                api28.check_exports(targets.ARM, library, ref.BINDINGS, '\n'.join(names))
                for name in names:
                    with self.subTest(symbol=name), self.assertRaisesRegex(ValueError, name.split('@')[0]):
                        other = name.replace('@@', '@') if '@@' in name else name + '@@LIBANDROID'
                        exports = '\n'.join(other if export == name else export for export in names)
                        api28.check_exports(targets.ARM, library, ref.BINDINGS, exports)

    def test_source_matches_receipt(self):
        for ref in (buffers, neural):
            self.assertEqual(ref.device_program(), api28.device_program(targets.ARM, ref.probe.program(), ref.BINDINGS))
            self.assertIn(api28.media, ref.INPUTS)
            self.assertIn('build/zx-modules.so', ref.probe.MODULE_INPUTS)

    def test_all_bound_paths_required(self):
        # Exercise the parser with known link stub hashes, without reading a phone.
        paths = {'/system/lib/' + lib for lib in neural.BINDINGS.values()}
        known = {sharedmem.LIBRARY: neural.ANDROID_STUBS[targets.ARM]}
        expected = {**known, neural.LIBRARY: neural.STUBS[targets.ARM]}
        primary, helper = (expected[path] + '  ' + path for path in (neural.LIBRARY, sharedmem.LIBRARY))
        text = primary + '\n' + helper
        self.assertEqual(api28.parse_hashes(text, paths, known), expected)
        for bad in (primary, helper, text + '\n' + helper, text[1:], text.replace('/lib/', '/lib64/'),
                    text.replace(known[sharedmem.LIBRARY], neural.ANDROID_STUBS[targets.X64]),
                    text + '\n' + primary.replace(neural.LIBRARY, buffers.LIBRARY)):
            with self.subTest(text=bad), self.assertRaises(ValueError):
                api28.parse_hashes(bad, paths, known)
