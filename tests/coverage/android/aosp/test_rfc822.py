from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest

import rfc822
import text_utils as zx
import value_classes as values


class MailTokens(unittest.TestCase):
    def test_android_reference(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            probe = values.build(root, rfc822.generate)['probes']['MailTokens']
            self.assertEqual(len(probe['ids']), 19)
            self.assertEqual(probe['output'].splitlines()[14:17], ['27/46', '0/31/50', '[a, , ]'])
            for profile in ('android-37.0', 'android-37.0-source'):
                with self.subTest(profile=profile):
                    image = zx.compile_image(root, root / 'MailTokens.java', profile)
                    self.assertEqual(zx.run_image(image).decode(), probe['output'])

            # Check every cursor position, malformed input and null values outside
            # the straight-line coverage caller. No additional IDs are claimed.
            caller = root / 'MailEdges.java'
            caller.write_text(r'''import android.text.util.Rfc822Token;
import android.text.util.Rfc822Tokenizer;
import static android.text.util.Rfc822Token.*;
import static android.text.util.Rfc822Tokenizer.tokenize;
public class MailEdges {
    static void check(String s) {
        Rfc822Tokenizer tokenizer = new Rfc822Tokenizer();
        StringBuilder text = new StringBuilder(s);
        for (int i = 0; i <= s.length(); i++) {
            System.out.println(tokenizer.findTokenStart(text, i) + "/" + tokenizer.findTokenEnd(text, i));
        }
        Rfc822Token[] tokens = tokenize(text);
        System.out.println(tokens.length);
        for (int i = 0; i < tokens.length; i++) {
            Rfc822Token token = tokens[i];
            System.out.println(token.getName() + "|" + token.getAddress() + "|" + token.getComment());
        }
    }
    public static void main(String[] args) {
        check("");
        check(";,  (only comment) ,<>,   ;");
        check("A  \" B  C \"  Z (x(y,z)\\)w)<a,b> ;  \"D\\\"e\"<x><y>,z");
        check("a <open,; b");
        check("b (unterminated (nested)\\");
        check("c \"unfinished,\\");
        check("𐐀 <x>,   Éva ; <y>");
        android.text.util.Rfc822Token t = new android.text.util.Rfc822Token(null, null, null);
        System.out.println(t.hashCode() + "/" + t.toString());
        t.setName(""); t.setComment("note");
        System.out.println("[" + t.toString() + "]");
        System.out.println(quoteNameIfNecessary("A-B"));
        System.out.println(android.text.util.Rfc822Token.quoteComment("(x)"));
        String name = t.getName();
        System.out.println(name.length());
        try { Rfc822Tokenizer.tokenize(null); }
        catch (NullPointerException e) { System.out.println("null text"); }
        try { Rfc822Token.quoteName(null); }
        catch (NullPointerException e) { System.out.println("null name"); }
        System.out.println(new Rfc822Tokenizer().terminateToken(null));
        try { Rfc822Tokenizer.tokenize("x", null); }
        catch (NullPointerException e) { System.out.println("null collection"); }
    }
}''')
            jar = values.platform_jar()
            classes = root / 'classes'
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem], timeout=20)
            self.assertTrue(expected.endswith(b'null collection\n'))
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), expected)

    def test_widget_callback(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'MailWidget.java'
            caller.write_text('''import android.text.util.Rfc822Tokenizer;
import android.widget.MultiAutoCompleteTextView.Tokenizer;
public class MailWidget { public static void main(String[] args) {
    Tokenizer k = new Rfc822Tokenizer();
    System.out.println(k.findTokenEnd("abc,def", 0));
    System.out.println(k.findTokenStart("abc,def", 6));
    System.out.println(k.terminateToken("abc"));
}}''')
            self.assertEqual(zx.run_image(zx.compile_image(root, caller)), b'3\n4\nabc, \n')

    def test_invalid_calls(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            caller = root / 'InvalidMail.java'
            for stmt in ['new Rfc822Token()', 'new Rfc822Tokenizer(1)', 'Rfc822Token.quoteComment()',
                         'Rfc822Tokenizer.tokenize()', 'Rfc822Tokenizer.tokenize("x", 1)', 'new Rfc822Tokenizer().findTokenStart("a")']:
                caller.write_text('import android.text.util.*; public class InvalidMail { '
                                  'public static void main(String[] args) { ' + stmt + '; }}')
                with self.subTest(stmt=stmt), self.assertRaises(subprocess.CalledProcessError):
                    zx.compile_image(root, caller)
