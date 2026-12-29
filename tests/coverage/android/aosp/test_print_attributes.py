from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

import print_attributes as printing
import text_utils as zx
import value_classes as values


class PrintAttributes(unittest.TestCase):
    def test_print_table(self):
        with ZipFile(values.ARCHIVE) as archive, ZipFile(values.platform_jar()) as platform:
            _, fields = printing.extract(archive, platform)
        self.assertEqual(len(fields), 95)
        self.assertEqual(fields['ISO_A4'][1:3], (8270, 11690))
        self.assertEqual(printing.HEADER.read_text(), printing.header(fields))

    def test_print_values(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probes = values.build(root, printing.generate)['probes']
            self.assertEqual([len(p['ids']) for p in probes.values()], [32, 32, 31, 27])
            for name, probe in probes.items():
                for profile in ('android-37.0-source', 'android-37.0'):
                    with self.subTest(name=name, profile=profile):
                        image = zx.compile_image(root, root / (name + '.java'), profile)
                        self.assertEqual(zx.run_image(image).decode(), probe['output'])
            self.compare_edges(root)

    def compare_edges(self, root):
        # Object identity and typed catches introduce branches. These extra
        # reference comparisons run separately and do not add to the total.
        caller = root / 'PrintEdges.java'
        lines = ['''import android.print.PrintAttributes;
import android.print.PrintAttributes.*;
import static android.print.PrintAttributes.MediaSize.*;
import static android.print.PrintAttributes.Margins.NO_MARGINS;
public class PrintEdges { public static void main(String[] args) {
    PrintAttributes.MediaSize a = PrintAttributes.MediaSize.ISO_A4;
    MediaSize square = new MediaSize("x", "X", 1, 1);
    android.print.PrintAttributes.Margins m = new android.print.PrintAttributes.Margins(0, 0, 0, 0);
    System.out.println(a == ISO_A4);
    System.out.println(a.asPortrait() == a);
    System.out.println(a.asLandscape() == a.asLandscape());
    System.out.println(square.asLandscape() == square);
    System.out.println(square.asPortrait() == square);
    System.out.println(NO_MARGINS == Margins.NO_MARGINS);
    System.out.println(m == NO_MARGINS);
    System.out.println(square.equals(new Resolution("x", "X", 1, 1)));''']
        for kind in ('MediaSize', 'Resolution'):
            for args in ('"", "L", 1, 1', 'null, "L", 1, 1', '"id", "", 1, 1', '"id", null, 1, 1',
                         '"id", "L", 0, 1', '"id", "L", 1, -1', '"id", "", 0, 0'):
                lines.append(f'try {{ new {kind}({args}); System.out.println("accepted"); }} '
                             'catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }')
        caller.write_text('\n'.join(lines) + '\n}}\n')
        jar = values.platform_jar()
        classes = root / 'classes'
        subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                        '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
        expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem], timeout=20)
        self.assertNotIn(b'accepted', expected)
        self.assertEqual(len(expected.splitlines()), 22)
        self.assertEqual(zx.run_image(zx.compile_image(root, caller)), expected)

    def test_reject_hidden_constructor(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'PrintHidden.java'
            caller.write_text('''import android.print.PrintAttributes.MediaSize;
public class PrintHidden { public static void main(String[] args) {
    new MediaSize("id", "android", 1, 2, 3);
}}''')
            with self.assertRaises(subprocess.CalledProcessError):
                zx.compile_image(root, caller)
