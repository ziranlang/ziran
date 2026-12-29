from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import splitter
import text_utils as zx
import value_classes as values


EDGES = '''import android.text.TextUtils;
import java.util.Iterator;
public class SplitEdges {
    static void scan(TextUtils.SimpleStringSplitter s, String text) {
        s.setString(text);
        Iterator<String> cursor = s.iterator();
        System.out.println(cursor == s);
        while (cursor.hasNext()) System.out.println("[" + cursor.next() + "]");
        try { System.out.println("tail[" + s.next() + "]"); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("past end"); }
        try { s.next(); }
        catch (StringIndexOutOfBoundsException e) { System.out.println("exhausted"); }
    }
    public static void main(String[] args) {
        TextUtils.SimpleStringSplitter s = new TextUtils.SimpleStringSplitter('|');
        try { s.next(); }
        catch (NullPointerException e) { System.out.println("uninitialized"); }
        scan(s, "");
        scan(s, "|");
        scan(s, "||");
        scan(s, "|a||b|");
        scan(s, "𐐀|🍵|é");
        scan(s, "single");
        s.setString("old|state");
        s.next();
        try { s.setString(null); }
        catch (NullPointerException e) { System.out.println(s.hasNext()); }
        try { s.next(); }
        catch (NullPointerException e) { System.out.println("null reset"); }
        s.setString("one|two|three");
        Iterator<String> i = s.iterator();
        System.out.println(i.next());
        try { s.remove(); }
        catch (UnsupportedOperationException e) { System.out.println("immutable"); }
        System.out.println(s.next());
        s.setString("new|text");
        System.out.println(i.next());
        for (String part : s) System.out.println(part);
        System.out.println(s.hasNext());
        scan(new android.text.TextUtils.SimpleStringSplitter('。'), "漢。字。。");
    }
}'''


class SimpleStringSplitter(unittest.TestCase):
    def test_android_reference(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probe = values.build(root, splitter.generate)['probes']['SplitTokens']
            self.assertEqual(len(probe['ids']), 6)
            self.assertEqual(probe['output'].splitlines()[-1], 'true')
            jar = values.platform_jar()
            classes = root / 'classes'
            caller = root / 'SplitEdges.java'
            caller.write_text(EDGES)
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem],
                                               text=True, timeout=20)
            self.assertIn('one\nimmutable\ntwo\nnew\ntext\nfalse\n', expected)
            for profile in ('android-37.0', 'android-37.0-source'):
                for path, output in [(root / 'SplitTokens.java', probe['output']), (caller, expected)]:
                    with self.subTest(profile=profile, caller=path.name):
                        image = zx.compile_image(root, path, profile)
                        self.assertEqual(zx.run_image(image).decode(), output)
            code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-classpath', classes,
                                            '-c', '-p', 'SplitTokens'], text=True)
            for fragment in ('remove:()V', 'UnsupportedOperationException', 'iconst_1', 'Method rejectsRemove:'):
                with self.subTest(fragment=fragment), self.assertRaisesRegex(ValueError, 'unsupported remove'):
                    values.check_main(code.replace(fragment, 'removed'), probe['ids'], set(probe['ids']),
                                      rejects_remove=splitter.OWNER)

    def test_imports(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'SplitScope.java'
            for package, name in [('android.text', 'TextUtils.SimpleStringSplitter'),
                                  ('android.text.TextUtils', 'SimpleStringSplitter')]:
                caller.write_text(f'''import {package}.*;
public class SplitScope {{ public static void main(String[] args) {{
    char delimiter = ',';
    {name} s = new {name}(delimiter);
    s.setString("abc,xyz");
    System.out.println(s.iterator().next().length());
    System.out.println(s.next());
}}}}''')
                with self.subTest(package=package):
                    self.assertEqual(zx.run_image(zx.compile_image(root, caller)), b'3\nxyz\n')
            caller.write_text('''import android.text.*;
class TextUtils { static int value() { return 42; } }
public class SplitScope { public static void main(String[] args) {
    System.out.println(TextUtils.value());
}}''')
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), b'42\n')

    def test_invalid_signatures(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'BadSplit.java'
            for call in ['()', '("x")', '(44)', "(',', '.')", "(',').next(1)", "(',').setString(7)"]:
                caller.write_text('import android.text.TextUtils.SimpleStringSplitter; '
                                  'public class BadSplit { public static void main(String[] args) { '
                                  'new SimpleStringSplitter' + call + '; }}')
                with self.subTest(call=call), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)
