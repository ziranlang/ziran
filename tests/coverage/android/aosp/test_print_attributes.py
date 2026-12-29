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
            self.assertEqual([len(p['ids']) for p in probes.values()], [32, 32, 31, 27, 16, 12, 8])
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
import android.print.PrintDocumentInfo;
import android.print.PageRange;
import static android.print.PageRange.*;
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
    System.out.println(square.equals(new Resolution("x", "X", 1, 1)));
    Builder b = new Builder();
    PrintAttributes live = b.build();
    System.out.println(live.getMediaSize() == null);
    System.out.println(live.getResolution() == null);
    System.out.println(live.getMinMargins() == null);
    System.out.println(b.setMediaSize(a).setMinMargins(m) == b);
    System.out.println(live == b.build());
    System.out.println(live.getMediaSize() == a);
    System.out.println(live.equals(new PrintAttributes.Builder().build()));
    System.out.println(live.toString());
    b.setMediaSize(null).setMinMargins(null).setResolution(null);
    System.out.println(live.equals(new PrintAttributes.Builder().build()));
    b.setColorMode(1).setDuplexMode(1);
    PrintDocumentInfo.Builder d = new PrintDocumentInfo.Builder("file.pdf");
    System.out.println(d.build() == d.build());
    System.out.println(d.setPageCount(-1).setContentType(-1) == d);
    PrintDocumentInfo unknown = d.build();
    System.out.println(unknown.toString());
    System.out.println(unknown.equals(d.setPageCount(0).build()));
    System.out.println(unknown.equals(d.setContentType(42).build()));
    System.out.println(d.setPageCount(2147483647).build().hashCode());
    System.out.println(ALL_PAGES == PageRange.ALL_PAGES);
    System.out.println(ALL_PAGES == new PageRange(0, 2147483647));
    System.out.println(new PageRange(0,0).equals(unknown));''']
        for kind in ('MediaSize', 'Resolution'):
            for args in ('"", "L", 1, 1', 'null, "L", 1, 1', '"id", "", 1, 1', '"id", null, 1, 1',
                         '"id", "L", 0, 1', '"id", "L", 1, -1', '"id", "", 0, 0'):
                lines.append(f'try {{ new {kind}({args}); System.out.println("accepted"); }} '
                             'catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }')
        for call in ('b.setColorMode(0)', 'b.setColorMode(3)', 'b.setColorMode(4)', 'b.setDuplexMode(0)',
                     'b.setDuplexMode(5)', 'b.setDuplexMode(-1)', 'b.setDuplexMode(8)',
                     'new PrintDocumentInfo.Builder(null)', 'new PrintDocumentInfo.Builder("")',
                     'd.setPageCount(-2)', 'new PageRange(-1,-2)', 'new PageRange(4,-1)', 'new PageRange(3,2)'):
            lines.append(f'try {{ {call}; System.out.println("accepted"); }} '
                         'catch (IllegalArgumentException e) { System.out.println(e.getMessage()); }')
        lines.extend(['System.out.println(live.toString());', 'System.out.println(d.build().toString());'])
        caller.write_text('\n'.join(lines) + '\n}}\n')
        jar = values.platform_jar()
        classes = root / 'classes'
        subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                        '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
        expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem], timeout=20)
        self.assertNotIn(b'accepted', expected)
        self.assertEqual(len(expected.splitlines()), 55)
        for profile in ('android-37.0-source', 'android-37.0'):
            self.assertEqual(zx.run_image(zx.compile_image(root, caller, profile)), expected)

    def test_reject_hidden_constructor(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'PrintHidden.java'
            for expression in ('new MediaSize("id", "android", 1, 2, 3)', 'new PrintAttributes()',
                               'new PrintDocumentInfo()', 'new PrintAttributes.Builder(1)',
                               'new PrintDocumentInfo.Builder()', 'new PageRange(1)'):
                caller.write_text('import android.print.*; import android.print.PrintAttributes.MediaSize;\n'
                                  'public class PrintHidden { public static void main(String[] args) {\n'
                                  + expression + ';\n}}')
                with self.subTest(expression=expression), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)
