from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import text_boundaries as boundaries
import text_utils as zx
import value_classes as values


EDGES = r'''import android.text.TextUtils;
class RecordedText implements CharSequence {
    public int length() { System.out.println("length"); return 3; }
    public char charAt(int i) {
        System.out.println("read " + i);
        return "a𐐀".charAt(i);
    }
    public CharSequence subSequence(int start, int end) { return "a𐐀".substring(start, end); }
    public String toString() { return "a𐐀"; }
}
public class OffsetEdges {
    static void checkNull(int i) {
        try { System.out.println(TextUtils.getOffsetBefore(null, i)); }
        catch (NullPointerException e) { System.out.println("before-null"); }
        try { System.out.println(TextUtils.getOffsetAfter(null, i)); }
        catch (NullPointerException e) { System.out.println("after-null"); }
    }
    static void check(CharSequence s, int i) {
        try { System.out.println(TextUtils.getOffsetBefore(s, i)); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("before-bounds"); }
        try { System.out.println(TextUtils.getOffsetAfter(s, i)); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("after-bounds"); }
    }
    static void scan(CharSequence s) {
        for (int i = -2; i <= s.length() + 2; i++) check(s, i);
    }
    public static void main(String[] args) {
        check("é", 0);
        check("👩‍💻", 0);
        check("🇵🇾", 4);
        check("", -1);
        check("", 1);
        checkNull(0);
        checkNull(1);
        checkNull(2);
        scan(new String(new char[]{(char)56320, (char)55296, 'a', (char)56320, (char)55296}));
        scan(new RecordedText());
        scan("");
        scan("a");
        String s = "a𐐀é👩‍💻🇵🇾\r\nहिन्दी👍🏽中";
        scan(s);
        StringBuilder b = new StringBuilder(s);
        scan(b);
        b.append("𐐀");
        scan(b);
        check(s, -2147483648);
        check(s, 2147483647);
        System.out.println(Character.codePointBefore(s, 3));
        System.out.println(Character.offsetByCodePoints(s, 3, -1));
        try { System.out.println(Character.codePointBefore(s, 0)); }
        catch (IndexOutOfBoundsException e) { System.out.println("before-start"); }
        try { System.out.println(Character.offsetByCodePoints(s, 1, -2)); }
        catch (IndexOutOfBoundsException e) { System.out.println("past-start"); }
    }
}'''


class TextBoundaries(unittest.TestCase):
    def test_android_reference(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probe = boundaries.build(root)['probes']['Cursor']
            self.assertEqual(len(probe['ids']), 3)
            self.assertEqual(probe['output'], 'true/56192\n2/2\n1/4\n')
            classes = root / 'classes'
            caller = root / 'OffsetEdges.java'
            caller.write_text(EDGES)
            jar = values.platform_jar()
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem],
                                               text=True, timeout=20)
            self.assertEqual(expected.splitlines()[:16], [
                '0', '1', '0', '2', '2', '4', 'before-bounds', '0', '0', 'after-bounds',
                '0', 'after-null', '0', 'after-null', 'before-null', 'after-null'])
            for profile in ('android-37.0', 'android-37.0-source'):
                for path, output in [(root / 'Cursor.java', probe['output']), (caller, expected)]:
                    with self.subTest(profile=profile, caller=path.name):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), output)

            code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-classpath', classes,
                                            '-c', '-p', 'Cursor'], text=True)
            for fragment in ('// class Cursor', 'dup', 'android/text/SegmentFinder."<init>":()V',
                             'public Cursor();', '// Method "<init>":()V'):
                with self.subTest(fragment=fragment), self.assertRaisesRegex(ValueError, 'superclass'):
                    values.check_main(code.replace(fragment, 'removed'), probe['ids'], set(probe['ids']),
                                      'Cursor', boundaries.BASE)

    def test_invalid_calls(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'Cursor.java'
            for old, new in [('super();', 'super(1);'), ('new Cursor()', 'new SegmentFinder()'),
                             ('getOffsetAfter(s, 0)', 'getOffsetAfter(s)'),
                             ('getOffsetBefore(s, 4)', 'getOffsetBefore(42, 4)')]:
                caller.write_text(boundaries.CALLER.replace(old, new))
                with self.subTest(new=new), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)
