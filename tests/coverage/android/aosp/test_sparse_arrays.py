from hashlib import sha256
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import sparse_arrays
import summary
import text_utils as zx
import value_classes as values


EDGES = '''import android.util.*;
public class SparseEdges {
    public static void main(String[] args) {
        android.util.SparseLongArray longs = new android.util.SparseLongArray(0);
        SparseIntArray ints = new SparseIntArray();
        SparseBooleanArray bits = new SparseBooleanArray();
        try { new SparseIntArray(-1); }
        catch (NegativeArraySizeException e) { System.out.println("capacity"); }
        try { bits.keyAt(0); }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println("key"); }
        longs.put(9, 4294967297L);
        try { longs.valueAt(-1); }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println("value"); }
        ints.append(3, 7);
        ints.append(3, 11);
        try { ints.removeAt(1); }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println("remove"); }
        try { ints.setValueAt(-1, 5); }
        catch (ArrayIndexOutOfBoundsException e) { System.out.println("set"); }
        System.out.println(ints.clone().get(3) + "/" + longs.clone().valueAt(0));
        System.out.println(ints.indexOfKey(0) + "/" + ints.indexOfKey(4) + "/" + ints.indexOfValue(7));
        bits.put(1, true);
        SparseBooleanArray copy = bits.clone();
        copy.setValueAt(0, false);
        System.out.println(bits.hashCode() + "/" + copy.hashCode() + "/" + bits.equals(copy));
        bits.clear();
        bits.append(-1, false);
        System.out.println(bits.get(-1, true) + "/" + bits.get(1, true));
    }
}'''


class SparseArrays(unittest.TestCase):
    def test_android_sources(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, sparse_arrays.generate)['probes']
            self.assertEqual([len(p['ids']) for p in probes.values()], [17, 16, 19])
            rows = []
            cases = {}
            for name, probe in probes.items():
                path = root / (name + '.java')
                rows.append([name, probe['ids'], sha256(path.read_bytes()).hexdigest(), probe['output']])
                cases[path] = probe['output']
                lines = probe['output'].splitlines()
                self.assertEqual(lines[1], '0/12462')
                self.assertEqual(lines[9], '1/-4/-5')
                self.assertEqual(lines[-1], '{}/-1/5')
            edges = root / 'SparseEdges.java'
            edges.write_text(EDGES)
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, edges], check=True)
            cases[edges] = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, edges.stem],
                                                   text=True, timeout=20)
            self.assertEqual(cases[edges].splitlines(), ['capacity', 'key', 'value', 'remove', 'set',
                             '11/4294967297', '-1/-2/-1', '33/32/false', 'false/true'])
            for path, expected in cases.items():
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(caller=path.name, profile=profile):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), expected)
            self.assertEqual(sha256(summary.encode(rows)).hexdigest(), summary.SOURCE_FIXTURES['sparse_arrays'])

    def test_invalid_calls(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            path = root / 'BadSparse.java'
            for call in ('new SparseLongArray(1, 2)', 'a.setValueAt(0, 1L)', 'a.put(2)',
                         'a.keys.push(1)', 'a.get()', 'a.get(1, 2, 3)', 'a.append(true, 3L)', 'a.put(0, false)'):
                path.write_text('import android.util.SparseLongArray; public class BadSparse { '
                                'public static void main(String[] args) { SparseLongArray a = new SparseLongArray(); '
                                + call + '; }}')
                with self.subTest(call=call), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, path)
