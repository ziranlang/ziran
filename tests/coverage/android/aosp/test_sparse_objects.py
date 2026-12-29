from hashlib import sha256
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import sparse_objects
import summary
import text_utils as zx
import value_classes as values


class ObjectSparseArrays(unittest.TestCase):
    def test_android_sources(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, sparse_objects.generate)['probes']
            self.assertEqual([len(p['ids']) for p in probes.values()], [23, 18])
            rows = []
            for name, probe in probes.items():
                path = root / (name + '.java')
                rows.append([name, probe['ids'], sha256(path.read_bytes()).hexdigest(), probe['output']])
                lines = probe['output'].splitlines()
                self.assertEqual(lines[0], '{}/capacity/remove/key/value/set/x')
                self.assertEqual(lines[4], 'null/absent')
                self.assertEqual(lines[9], '0/-1/2/1')
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(caller=path.name, profile=profile):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])
            self.assertEqual(sha256(summary.encode(rows)).hexdigest(), summary.SOURCE_FIXTURES['sparse_objects'])

    def test_identity_and_compaction(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            values.build(root, sparse_objects.generate)
            path = root / 'SparseEdges.java'
            path.write_text(EDGES)
            classes = root / 'classes'
            jar = values.platform_jar()
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, path], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, path.stem],
                                               text=True, timeout=20)
            self.assertEqual(expected.splitlines(), ['true/true/-1/0', '8/7', 'false/true', 'true/false',
                                                     '{1=a, 2=b, 4=d}', '{1=a, 2=b}', 'range', '{}',
                                                     '{-2=x, 4294967298=y}', 'true/false'])
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(zx.run_image(zx.compile_image(root, path, profile)).decode(), expected)

    def test_invalid_calls(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            path = root / 'BadSparse.java'
            for call in ('a.put(1, true)', 'a.removeAtRange(1)', 'a.get()', 'a.contains(0, 2)',
                         'a.contentEquals("x")', 'a.contentEquals(b)', 'a.compact()', 'b.set(0, "x")',
                         'b.removeAtRange(0, 1)', 'b.contentHashCode()', 'new SparseArray<String>(1, 2)'):
                path.write_text('import android.util.*; public class BadSparse { public static void main(String[] args) {'
                                'SparseArray<String> a = new SparseArray<>(); '
                                'LongSparseArray<String> b = new LongSparseArray<>(); ' + call + '; }}')
                with self.subTest(call=call), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, path)


EDGES = '''import android.util.*;
class Cell {
    int value = 7;
    public boolean equals(Object other) { return other instanceof Cell; }
    public int hashCode() { return 17; }
}
public class SparseEdges {
    public static void main(String[] args) {
        android.util.SparseArray<Cell> a = new android.util.SparseArray<>(2);
        SparseArray<Cell> b = new SparseArray<Cell>();
        Cell first = new Cell();
        Cell second = new Cell();
        a.put(-3, first);
        b.put(-3, second);
        System.out.println(a.contentEquals(b) + "/" + (a.contentHashCode() == b.contentHashCode())
                + "/" + a.indexOfValue(second) + "/" + a.indexOfValue(first));
        SparseArray<Cell> copy = a.clone();
        first.value = 8;
        System.out.println(copy.get(-3).value + "/" + b.get(-3).value);
        b.put(-3, null);
        System.out.println(a.contentEquals(b) + "/" + b.contains(-3));
        Object obj = a;
        System.out.println((obj instanceof SparseArray) + "/" + (obj instanceof LongSparseArray));
        SparseArray<String> s = new SparseArray<>(4);
        s.put(1, "a"); s.put(3, "c"); s.put(4, "d");
        s.delete(3); s.put(2, "b");
        s.removeAtRange(1, 2147483647);
        System.out.println(s.toString());
        s.removeAtRange(2, 20);
        System.out.println(s.toString());
        try { s.removeAtRange(-1, 1); }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println("range"); }
        s.removeAt(0); s.removeAt(0); s.removeAt(1);
        System.out.println(s.toString());
        LongSparseArray<String> wide = new LongSparseArray<>(2);
        wide.put(-2, "x"); wide.put(2, "z"); wide.delete(2); wide.append(4294967298L, "y");
        System.out.println(wide.toString());
        Object w = wide;
        System.out.println((w instanceof LongSparseArray) + "/" + (w instanceof SparseArray));
    }
}'''
