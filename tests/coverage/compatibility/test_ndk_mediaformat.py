"""Reject address-only references, untested keys and incomplete media checks."""

import unittest

import ndk_extractor as extractor
import ndk_extractor_reference as wave
import ndk_mediaformat as probe
import ndk_mediaformat_reference as reference
from ndk_mediaformat_cases import KEYS


class MediaFormat(unittest.TestCase):
    def test_exact_exports(self):
        names = {'AMediaFormat_new', 'AMediaFormat_toString'}
        for kind in ('Int32', 'Int64', 'Float', 'Double', 'Size', 'Rect', 'String', 'Buffer'):
            names.update(('AMediaFormat_set' + kind, 'AMediaFormat_get' + kind))
        self.assertEqual(len(KEYS), 66)
        self.assertEqual(len(set(KEYS.values())), 66)
        self.assertNotIn('AMEDIAFORMAT_KEY_TITLE', KEYS)
        self.assertEqual(set(probe.groups()), names | KEYS.keys())
        self.assertEqual(probe.LIBRARIES, dict.fromkeys(probe.groups(), 'libmediandk.so'))
        self.assertEqual(sum(map(len, probe.groups().values())), 111)

    def test_require_calls_data_slots_and_dynamic_imports(self):
        names = sorted(set(probe.groups()) | {'AMediaFormat_delete'})
        imports = '\n'.join(names)
        relocs = '\n'.join('0 0 ' + ('R_ARM_GOT_PREL' if name in KEYS else 'R_ARM_CALL') + ' 0 ' + name
                           for name in names)
        reference.check_symbols(relocs, imports)
        for name in ('AMediaFormat_getRect', 'AMEDIAFORMAT_KEY_WIDTH'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                reference.check_symbols(relocs, imports.replace(name, ''))
        with self.assertRaisesRegex(ValueError, 'AMediaFormat_getBuffer'):
            reference.check_symbols(relocs.replace('R_ARM_CALL 0 AMediaFormat_getBuffer',
                                                   'R_ARM_GOT_PREL 0 AMediaFormat_getBuffer'), imports)
        with self.assertRaisesRegex(ValueError, 'AMEDIAFORMAT_KEY_HEIGHT'):
            reference.check_symbols(relocs.replace('R_ARM_GOT_PREL 0 AMEDIAFORMAT_KEY_HEIGHT', ''), imports)

    def test_missing_failed_and_duplicate_rows(self):
        rows = [name + ' 1' * len(cases) for name, cases in probe.groups().items()]
        for bad in (rows[1:], rows + rows[-1:], [rows[0][:-1] + '0', *rows[1:]],
                    [*rows[:-1], rows[-1][:-2]], [*rows[:-1], rows[-1][:-1] + '0']):
            with self.assertRaises(ValueError):
                reference.validate('\n'.join(bad))


class MediaExtractor(unittest.TestCase):
    def test_only_observed_calls_count(self):
        methods = {'new', 'setDataSourceFd', 'getTrackCount', 'getFileFormat', 'getTrackFormat',
                   'selectTrack', 'unselectTrack', 'readSampleData', 'getSampleTime', 'getSampleSize',
                   'getSampleTrackIndex', 'getSampleFlags', 'advance', 'seekTo'}
        names = {'AMediaExtractor_' + method for method in methods}
        self.assertEqual(set(extractor.groups()), names)
        self.assertTrue(wave.HELPERS.isdisjoint(names))
        self.assertEqual(extractor.LIBRARIES, dict.fromkeys(names, 'libmediandk.so'))

    def test_require_calls_and_imports(self):
        names = sorted(set(extractor.groups()) | wave.HELPERS)
        imports = '\n'.join(names)
        relocs = '\n'.join('0 0 R_ARM_CALL 0 ' + name for name in names)
        args = extractor, wave.HELPERS, set()
        reference.check_symbols(relocs, imports, *args)
        for name in ('AMediaExtractor_seekTo', 'AMediaFormat_getInt64', 'AMediaExtractor_delete'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                reference.check_symbols(relocs, imports.replace(name, ''), *args)
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, name):
                address = relocs.replace('R_ARM_CALL 0 ' + name, 'R_ARM_GOT_PREL 0 ' + name)
                reference.check_symbols(address, imports, *args)

    def test_complete_and_passing_output_required(self):
        rows = [name + ' 1' * len(cases) for name, cases in extractor.groups().items()]
        self.assertEqual(wave.validate('\n'.join(rows)), 32)
        for bad in (rows[1:], rows + rows[-1:], [rows[0][:-1] + '0', *rows[1:]],
                    [*rows[:-1], rows[-1][:-2]], [*rows[:-1], rows[-1][:-1] + '2']):
            with self.assertRaises(ValueError):
                wave.validate('\n'.join(bad))


if __name__ == '__main__':
    unittest.main()
