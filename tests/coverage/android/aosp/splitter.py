"""Run the original Android 37 SimpleStringSplitter on the host JVM."""
import json
from pathlib import Path
import sys

import value_classes as values

TEXT = 'android/text/TextUtils'
OWNER = TEXT + '$SimpleStringSplitter'
IDS = [OWNER + '#' + member for member in ('<init>(C)V', 'setString(Ljava/lang/String;)V',
                                          'iterator()Ljava/util/Iterator;', 'hasNext()Z',
                                          'next()Ljava/lang/String;', 'remove()V')]
CALLER = '''import android.text.TextUtils.SimpleStringSplitter;
public class SplitTokens {
    static boolean same(Object a, Object b) { return a == b; }
    static boolean rejectsRemove(SimpleStringSplitter splitter) {
        try { splitter.remove(); return false; }
        catch (UnsupportedOperationException e) { return true; }
    }
    static int scan(SimpleStringSplitter splitter) {
        int result = 0;
        for (int i = 0; i < 128; i++) {
            splitter.setString("、茶、、a𐐀、é、👩‍💻、");
            while (splitter.hasNext()) result += 1 + splitter.next().length();
        }
        return result;
    }
    public static void main(String[] args) {
        SimpleStringSplitter splitter = new SimpleStringSplitter('、');
        System.out.println(splitter.hasNext());
        splitter.setString("discard、unused");
        String first = splitter.next();
        splitter.setString("、茶、、a𐐀、é、👩‍💻、");
        System.out.println(first + "/" + splitter.next());
        System.out.println(same(splitter.iterator(), splitter));
        System.out.println(splitter.hasNext() + "/" + splitter.iterator().next());
        System.out.println(splitter.next() + "/" + splitter.next() + "/" + splitter.next() + "/" +
                           splitter.next() + "/" + splitter.hasNext() + "/" + scan(splitter));
        System.out.println(rejectsRemove(splitter));
    }
}
'''


def generate(archive, platform):
    if set(IDS) != values.members(platform.read(OWNER + '.class'), OWNER):
        raise ValueError('Unexpected SDK splitter surface')
    source = archive.read('src/' + TEXT + '.java').decode()
    body = source[source.index('    public interface StringSplitter extends'):
                  source.index('    public static CharSequence stringOrSpannedString')]
    text = 'package android.text;\nimport java.util.Iterator;\npublic class TextUtils {\n' + body + '}\n'
    return {TEXT: text}, {'SplitTokens': dict(source=CALLER, ids=IDS, rejects_remove=OWNER)}


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
