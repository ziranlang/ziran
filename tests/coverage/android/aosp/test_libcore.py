import unittest

import libcore


class LibcoreTest(unittest.TestCase):
    def test_signatures(self):
        self.assertEqual(libcore.signature('java/util/BitSet', '<init>', '(I)V'),
                         'java.util.BitSet.BitSet(int)')
        self.assertEqual(libcore.signature('java/util/Objects', 'equals',
                                           '([[I[Ljava/lang/Object;)Z'),
                         'java.util.Objects.equals(int[][],java.lang.Object[])')

    def test_line_specific_invocations(self):
        code = '''public static void main(java.lang.String[]);
     4: invokespecial #8   // Method java/util/BitSet."<init>":(I)V
    13: invokevirtual #12  // Method java/util/BitSet.get:(I)Z
    LineNumberTable:
      line 2: 0
      line 3: 10
'''
        ids = ['java/util/BitSet#<init>(I)V', 'java/util/BitSet#get(I)Z']
        libcore.verify_calls(code, ids)
        with self.assertRaisesRegex(ValueError, 'line 2'):
            libcore.verify_calls(code, ids[::-1])
        with self.assertRaisesRegex(ValueError, 'line 3'):
            libcore.verify_calls(code.replace('get:(I)Z', 'get:(II)Ljava/util/BitSet;'), ids)

    def test_separate_utility_owners(self):
        owners = set(libcore.UTILITY_OWNERS)
        self.assertEqual(len(owners), len(libcore.UTILITY_OWNERS))
        self.assertTrue(owners.isdisjoint(libcore.OWNERS))
        self.assertTrue(owners.isdisjoint(libcore.LIBRARY_MODULE))
        self.assertTrue(owners.isdisjoint(libcore.UTILITY_SUPPORT))
        self.assertIn('java/time/zone/ZoneOffsetTransitionRule', owners)

    def test_array_patch(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory

        cases = [dict(batch=True, api='java.util.Arrays.hashCode(int[])',
                      expression='java.util.Arrays.hashCode(new int[]{1,2,3})')]
        with TemporaryDirectory() as scratch:
            root = Path(scratch)
            report = libcore.build_patch(root, cases, 'arrays')
            self.assertEqual(report['probes']['ArrayProbe0']['output'], '30817\n')
            patch = root / 'patch/arrays'
            self.assertFalse((patch / 'dalvik').exists())
            self.assertFalse((patch / 'android').exists())
            self.assertTrue((patch / 'jdk/internal/util/AndroidArraysSupport.class').is_file())

    def test_interface_factories_exclude_virtual_dispatch(self):
        from zipfile import ZipFile

        entry = 'java/util/List.class'
        sdk = libcore.sdk
        with ZipFile(sdk.resolve_jar(sdk.load_pin())) as jar:
            data = jar.read(entry)
        methods = libcore.declarations(data, entry, static_only=True)
        self.assertIn(('of', '()Ljava/util/List;'), methods)
        self.assertIn(('sort', '(Ljava/util/Comparator;)V'), libcore.declarations(data, entry))
        self.assertNotIn(('sort', '(Ljava/util/Comparator;)V'), methods)
