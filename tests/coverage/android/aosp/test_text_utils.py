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
            self.assertEqual(len(ids), 16)
            self.assertEqual(expected.decode().splitlines(), [
                'true', 'true', 'false', 'true', 'false', 'true', 'false', '3', '3', '0',
                'a&lt;&amp;&gt;&#39;&quot;é', '123', 'aYZd', '1', '3', '-1', '2', '0', '2', '-1', '9',
                '4', '3', '-1', '1', '-1', '4', 'true', 'false', '501', '500', '499'])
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
