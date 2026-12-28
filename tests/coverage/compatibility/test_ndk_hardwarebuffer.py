"""Ensure CPU buffer checks use the versioned native window exports."""

import unittest

import ndk_api28_reference as api28
import ndk_hardwarebuffer as probe
import ndk_hardwarebuffer_reference as ref
import ndk_targets as targets


class HardwareBuffer(unittest.TestCase):
    def test_cases_and_cleanup(self):
        sizes = {'allocate': 5, 'describe': 3, 'acquire': 3, 'lock': 6, 'unlock': 3,
                 'sendHandleToUnixSocket': 9, 'recvHandleFromUnixSocket': 9}
        self.assertEqual({k: len(v) for k, v in probe.groups().items()},
                         {'AHardwareBuffer_' + k: n for k, n in sizes.items()})
        self.assertEqual(probe.LIBRARIES, dict.fromkeys(probe.groups(), 'libnativewindow.so'))
        self.assertEqual(ref.BINDINGS.keys() - probe.groups().keys(), {'AHardwareBuffer_release'})

    def test_library_paths(self):
        for abi in ref.STUBS:
            base = 'lib64' if abi in (targets.ARM64, targets.X64) else 'lib'
            text = api28.device_program(abi, probe.program(), ref.BINDINGS)
            self.assertEqual(text.count(f'"/system/{base}/libnativewindow.so"'), 8)
            self.assertNotIn('libandroid.so', text)
            for name in ref.BINDINGS:
                self.assertEqual(text.count(f'dladdr((const void *)&{name}, &info)'), 1)

    def test_reject_unversioned_aliases_and_address_only(self):
        for abi, branches in api28.BRANCHES.items():
            branch = min(branches)
            calls = '\n'.join(f'0 0 {branch} 0 {name}' for name in ref.BINDINGS)
            imports = '\n'.join(name + '@LIBNATIVEWINDOW' for name in ref.BINDINGS)
            api28.check_symbols(abi, calls, imports, ('AHardwareBuffer_',), ref.BINDINGS)
            for bad in (imports.replace('@LIBNATIVEWINDOW', '', 1), imports.replace('LIBNATIVEWINDOW', 'LIBC'),
                        imports + '\nAHardwareBuffer_lock', imports.split('\n', 1)[1]):
                with self.subTest(abi=abi, bad=bad), self.assertRaises(ValueError):
                    api28.check_symbols(abi, calls, bad, ('AHardwareBuffer_',), ref.BINDINGS)
            with self.assertRaisesRegex(ValueError, 'AHardwareBuffer_release'):
                address = calls.replace(branch + ' 0 AHardwareBuffer_release', 'R_GOT 0 AHardwareBuffer_release')
                api28.check_symbols(abi, address, imports, ('AHardwareBuffer_',), ref.BINDINGS)

    def test_failed_or_incomplete_pixels(self):
        rows = [name + ' 1' * len(cases) for name, cases in probe.groups().items()]
        self.assertEqual(ref.validate('\n'.join(rows)), 38)
        with self.assertRaises(ValueError):
            ref.validate('\n'.join(rows[:-1]))
        index = list(probe.groups()).index('AHardwareBuffer_lock')
        rows[index] = rows[index].replace(' 1', ' 0', 1)
        with self.assertRaisesRegex(ValueError, 'bounded partial write'):
            ref.validate('\n'.join(rows))
