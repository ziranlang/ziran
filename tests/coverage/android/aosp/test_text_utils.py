from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import text_utils as text


class TextOperations(unittest.TestCase):
    def test_android_source_and_zx(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            ids, expected = text.reference(root)
            self.assertEqual(len(ids), 20)
            self.assertEqual(expected.decode().splitlines(), [
                'true', 'true', 'false', 'true', 'false', 'true', 'false', '3', '3', '0',
                'a&lt;&amp;&gt;&#39;&quot;é', '123', 'aYZd', '1', '3', '-1', '2', '0', '2', '-1', '9',
                '4', '3', '-1', '1', '-1', '4', 'true', 'false', '501', '500', '499',
                '', 'é·null·東京·42', 'αnullβ', 'x🚀', '', '雪 → null → é', '0', '5[][é][][雪][]',
                '4[a][b][][]', '3[α][β][]', '1[abc]', '0', '4[][α][東京][]', '3[a][b][]'])
            caller = text.HERE / 'TextOperations.java'
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(text.run_image(text.compile_image(root, caller, profile)), expected)

    def test_archive_pin(self):
        with TemporaryDirectory() as tmp, patch.object(text, 'SHA256', '0' * 64):
            root = Path(tmp)
            with self.assertRaisesRegex(ValueError, 'pin'):
                text.reference(root)
            self.assertEqual(list(root.iterdir()), [])

    def test_import_and_bounds(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'TextBounds.java'
            caller.write_text('''import static android.text.TextUtils.*;
public class TextBounds {
    public static void main(String[] args) {
        System.out.println(indexOf("xp", 'x', -1));
        System.out.println(android.text.TextUtils.lastIndexOf("xp", 'x', 0));
        System.out.println(indexOf("xp", "", -1));
        System.out.println(indexOf("éΩé", 'Ω', 0, 2));
        System.out.println(indexOf("p🚀q", "q"));
        System.out.println(lastIndexOf("p🚀q", 'q', 3));
        System.out.println(indexOf(new StringBuilder("abb"), new StringBuilder("bb"), 1));
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < 501; i++) b.append("a");
        System.out.println(indexOf(b, 'a', 0, 502));
        System.out.println(lastIndexOf(b, 'a', -1, 500));
        try {
            System.out.println(indexOf("xp", 'x', 0, 3));
        } catch (RuntimeException e) {
            System.out.println("invalid end");
        }
        try {
            System.out.println(substring("abc", 2, 1));
        } catch (RuntimeException e) {
            System.out.println("invalid range");
        }
    }
}''')
            _, expected = text.reference(root, caller)
            self.assertEqual(expected, b'0\n0\n-1\n1\n3\n3\n1\n0\n500\ninvalid end\ninvalid range\n')
            self.assertEqual(text.run_image(text.compile_image(root, caller)), expected)

    def test_invalid_reverse_range(self):
        # An exception consumes Android's cached buffer. Use a fresh JVM for
        # the second invalid range so neither case needs native allocation.
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'ReverseBounds.java'
            caller.write_text('''import android.text.*;
public class ReverseBounds {
    public static void main(String[] args) {
        try {
            System.out.println(TextUtils.lastIndexOf("xp", 'p', -1, 1));
        } catch (RuntimeException e) {
            System.out.println("invalid start");
        }
    }
}''')
            _, expected = text.reference(root, caller)
            self.assertEqual(expected, b'invalid start\n')
            self.assertEqual(text.run_image(text.compile_image(root, caller)), expected)

    def test_null_and_empty_order(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'TextNulls.java'
            caller.write_text('''import android.text.TextUtils;
import java.util.regex.Pattern;
public class TextNulls {
    public static void main(String[] args) {
        Pattern missing = null;
        String expression = null;
        Object[] tokens = null;
        System.out.println(TextUtils.split("", missing).length);
        System.out.println(TextUtils.split("", expression).length);
        System.out.println(TextUtils.split("", "[").length);
        try {
            System.out.println(TextUtils.split("a", missing).length);
        } catch (NullPointerException e) {
            System.out.println("null pattern");
        }
        try {
            System.out.println(TextUtils.join(",", tokens));
        } catch (NullPointerException e) {
            System.out.println("null tokens");
        }
    }
}''')
            _, expected = text.reference(root, caller)
            self.assertEqual(expected, b'0\n0\n0\nnull pattern\nnull tokens\n')
            self.assertEqual(text.run_image(text.compile_image(root, caller)), expected)

    def test_dead_reference_is_not_coverage(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'TextOperations.java'
            source = (text.HERE / caller.name).read_text()
            call = 'System.out.println(TextUtils.htmlEncode('
            line, = [line for line in source.splitlines() if call in line]
            caller.write_text(source.replace(line, '').rstrip()[:-1] + 'static void unused() {\n' + line + '\n}}')
            with self.assertRaisesRegex(ValueError, 'Unexecuted'):
                text.reference(root, caller)

    def test_classification(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = text.HERE / 'TextClassification.java'
            ids, expected = text.reference(root, caller)
            self.assertEqual(len(ids), 4)
            self.assertEqual(expected.decode().splitlines(), [
                'false', 'true', 'false', 'false', 'true', 'false', 'false', 'false', 'false', 'true', 'true',
                'true', 'true', 'false', 'true', 'false', 'true', 'false',
                '0', '8192', '4096', '8192', '0', '0', '16384', '0', '20480', '8192', '16384', '4096'])
            for profile in ('android-37.0-source', 'android-37.0'):
                with self.subTest(profile=profile):
                    self.assertEqual(text.run_image(text.compile_image(root, caller, profile)), expected)

    def test_digit_boundaries_and_offsets(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'TextEdges.java'
            caller.write_text('''import static android.text.TextUtils.*;
@SuppressWarnings("deprecation")
public class TextEdges {
    public static void main(String[] args) {
        System.out.println(isDigitsOnly("٠9𝟠"));
        System.out.println(isDigitsOnly("٠9/"));
        System.out.println(isDigitsOnly("0:"));
        System.out.println(isDigitsOnly(new StringBuilder("9𝟠x")));
        System.out.println(isGraphic('\\ue000'));
        System.out.println(getCapsMode(null, 0, 16384));
        try {
            System.out.println(getCapsMode("ab", 3, 8192));
        } catch (IndexOutOfBoundsException e) {
            System.out.println("invalid offset");
        }
        try {
            System.out.println(getCapsMode("ab", 3, 16384));
        } catch (StringIndexOutOfBoundsException e) {
            System.out.println("string offset");
        }
        try {
            try {
                System.out.println(getCapsMode(null, 3, 16384));
            } catch (IndexOutOfBoundsException e) {
                System.out.println("wrong catch");
            }
        } catch (NullPointerException e) {
            System.out.println("null text");
        }
        try {
            throw new ArrayIndexOutOfBoundsException("array");
        } catch (IndexOutOfBoundsException e) {
            System.out.println("array offset");
        }
    }
}''')
            _, expected = text.reference(root, caller, classification=True)
            self.assertEqual(expected, b'true\nfalse\nfalse\nfalse\ntrue\n8192\ninvalid offset\n'
                             b'string offset\nnull text\narray offset\n')
            self.assertEqual(text.run_image(text.compile_image(root, caller)), expected)
