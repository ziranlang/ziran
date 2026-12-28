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

    def test_data_patch(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory

        cases = [dict(batch=True, api='java.util.Properties.getProperty(java.lang.String)',
                      setup='var d=new java.util.Properties();d.setProperty("fruit","fig");'
                            'var p=new java.util.Properties(d);', expression='p.getProperty("fruit")'),
                 dict(batch=True, api='java.util.zip.CRC32C.getValue()',
                      setup='var c=new java.util.zip.CRC32C();c.update(new byte[]{49,50,51,52,53,54,55,56,57});',
                      expression='c.getValue()')]
        with TemporaryDirectory() as scratch:
            root = Path(scratch)
            report = libcore.build(root, cases, 'data')
            self.assertEqual(report['modules'], ['java.base'])
            self.assertEqual(report['probes']['Libcore0']['output'], 'fig\n3808858755\n')
            self.assertTrue((root / 'patch/java/util/XMLUtils.class').is_file())

    def test_stream_patch(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory

        owners = set(libcore.STREAM_OWNERS)
        self.assertTrue(owners.isdisjoint(libcore.OWNERS + libcore.UTILITY_OWNERS + libcore.STREAM_SUPPORT))
        def probe(api, statement):
            return dict(batch=True, api=api, expression='value',
                        setup='int value;try{' + statement + '}catch(java.io.IOException e){throw new AssertionError(e);}')

        cases = [probe('java.io.DataInputStream.readInt()',
                       'value=new java.io.DataInputStream(new java.io.ByteArrayInputStream('
                       'new byte[]{1,2,3,4})).readInt();'),
                 probe('java.io.PipedReader.read()',
                       'var w=new java.io.PipedWriter();var r=new java.io.PipedReader(w);w.write(90);value=r.read();')]
        with TemporaryDirectory() as scratch:
            root = Path(scratch)
            report = libcore.build(root, cases, 'streams')
            self.assertEqual(report['probes']['Libcore0']['output'], '16909060\n90\n')
            for owner in libcore.STREAM_SUPPORT + ['libcore/io/IoUtils']:
                self.assertTrue((root / 'patch' / (owner + '.class')).is_file(), owner)

    def test_exception_modules(self):
        import json
        from pathlib import Path
        import subprocess
        from tempfile import TemporaryDirectory
        import summary

        script = '''import {methods} from './tests/coverage/java/methods.ts';
          console.log(JSON.stringify(methods.filter(t => t.id.startsWith('throwable-'))));'''
        cases = json.loads(subprocess.check_output(['node', '--input-type=module', '-e', script],
                                                   cwd=summary.ROOT))
        with TemporaryDirectory() as scratch:
            root = Path(scratch)
            report = libcore.build(root, cases, 'exceptions')
            self.assertEqual(report['modules'], ['java.base', 'java.prefs'])
            observed = {key: value for probe in report['probes'].values()
                        for key, value in zip(probe['ids'], probe['output'].splitlines(), strict=True)}
            self.assertEqual(len(observed), 382)
            self.assertEqual(len({key.split('#')[0] for key in observed}), 180)
            self.assertEqual(observed['java/lang/Exception#<init>(Ljava/lang/String;)V'],
                             'java.lang.Exception: detail 🌱')
            self.assertIn('java/util/prefs/BackingStoreException#<init>(Ljava/lang/Throwable;)V', observed)
            self.assertFalse((root / 'patch/java.base/java/lang/Throwable.class').exists())
            self.assertFalse((root / 'patch/java.base/java/util/prefs').exists())
            inventory = {row['id'] for row in summary.site_android.read_report()['results']}
            self.assertEqual(set(observed), libcore.exception_ids(inventory))

    def test_collection_patch(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory

        cases = [dict(batch=True, api='java.util.Collections.sort(java.util.List)', expression='false'),
                 dict(batch=True, api='java.util.Collections.binarySearch(java.util.List,java.lang.Object)',
                      expression='java.util.Collections.binarySearch(a,"lime")'),
                 dict(batch=True, api='java.util.Collections.binarySearch(java.util.List,java.lang.Object,'
                                      'java.util.Comparator)',
                      expression='java.util.Collections.binarySearch(a,"lime",c)'),
                 dict(batch=True, api='java.time.chrono.Chronology.getId()', expression='false')]
        with TemporaryDirectory() as scratch:
            root = Path(scratch)
            probe = libcore.build(root, cases, 'collections')['probes']['Libcore0']
            self.assertEqual(probe['output'], '2\n1\n')
            self.assertEqual(len(probe['ids']), 2)
            self.assertFalse((root / 'patch/dalvik').exists())
            self.assertTrue((root / 'patch/java/util/Collections.class').is_file())


class ArchivePatch(unittest.TestCase):
    def test_zip_reader(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory

        self.assertTrue(set(libcore.ARCHIVE_OWNERS).isdisjoint(
            libcore.OWNERS + libcore.UTILITY_OWNERS + libcore.STREAM_OWNERS))
        case = dict(batch=True, api='java.util.zip.ZipInputStream.getNextEntry()',
                    setup='String name;try{var out=new java.io.ByteArrayOutputStream();'
                          'var w=new java.util.zip.ZipOutputStream(out);'
                          'w.putNextEntry(new java.util.zip.ZipEntry("sample"));w.close();'
                          'var r=new java.util.zip.ZipInputStream(new java.io.ByteArrayInputStream(out.toByteArray()));'
                          'name=r.getNextEntry().getName();r.close();}catch(java.io.IOException e){throw new AssertionError(e);}',
                    expression='name')
        with TemporaryDirectory() as scratch:
            root = Path(scratch)
            report = libcore.build(root, [case], 'archives')
            self.assertEqual(report['probes']['Libcore0']['output'], 'sample\n')
            for owner in libcore.ARCHIVE_SUPPORT + libcore.ARCHIVE_OWNERS:
                self.assertTrue((root / 'patch' / (owner + '.class')).is_file(), owner)
