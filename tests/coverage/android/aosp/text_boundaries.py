"""Android 37 UTF-16 cursor movement and direct SegmentFinder construction."""
import json
from pathlib import Path
import sys

import value_classes as values

BASE = 'android/text/SegmentFinder'
TEXT = 'android/text/TextUtils'
SPANNED = 'android/text/Spanned'
IDS = [BASE + '#<init>()V', *(TEXT + '#getOffset' + direction + '(Ljava/lang/CharSequence;I)I'
                             for direction in ('Before', 'After'))]

CALLER = r'''import android.text.SegmentFinder;
import android.text.TextUtils;
public class Cursor extends SegmentFinder {
    public Cursor() { super(); }
    String text;
    public int previousStartBoundary(int i) {
        return i <= 0 ? SegmentFinder.DONE : TextUtils.getOffsetBefore(text, i);
    }
    public int nextEndBoundary(int i) {
        return i >= text.length() ? SegmentFinder.DONE : TextUtils.getOffsetAfter(text, i);
    }
    public int previousEndBoundary(int i) {
        int end = previousStartBoundary(i);
        return end == 0 ? SegmentFinder.DONE : end;
    }
    public int nextStartBoundary(int i) {
        int start = nextEndBoundary(i);
        return start == text.length() ? SegmentFinder.DONE : start;
    }
    static int walk(SegmentFinder f, int length) {
        int sum = 0;
        for (int pass = 0; pass < 128; pass++) {
            int i = 0;
            while (i < length) {
                i = f.nextEndBoundary(i);
                sum += i;
            }
            while (i > 0) {
                i = f.previousStartBoundary(i);
                sum += i;
            }
        }
        return sum;
    }
    public static void main(String[] args) {
        Cursor cursor = new Cursor();
        String s = "é👩‍💻🇵🇾\r\nहिन्दी𐐀👍🏽";
        cursor.text = s;
        StringBuilder b = new StringBuilder(s);
        System.out.println((cursor instanceof SegmentFinder) + "/" + walk(cursor, s.length()));
        System.out.println(TextUtils.getOffsetBefore(s, 4) + "/" + TextUtils.getOffsetBefore(b, 3));
        System.out.println(TextUtils.getOffsetAfter(s, 0) + "/" + TextUtils.getOffsetAfter(b, 2));
    }
}
'''


def generate(archive, platform):
    # Keep the original implicit constructor and abstract methods. Omit the
    # unused nested PrescribedSegmentFinder, including its validation imports.
    base = archive.read('src/' + BASE + '.java').decode()
    outer = base[base.index('public abstract class SegmentFinder'):base.index('    public static class Prescribed')]
    spanned = archive.read('src/' + SPANNED + '.java').decode()
    text = archive.read('src/' + TEXT + '.java').decode().splitlines(keepends=True)
    methods = ''.join(text[1139:1210])
    sources = {BASE: 'package android.text;\n' + outer.replace('@IntRange(from = 0) ', '') + '}\n',
               SPANNED: spanned.replace('@android.ravenwood.annotation.RavenwoodKeepWholeClass', ''),
               TEXT: 'package android.text;\nimport android.text.style.ReplacementSpan;\n'
                     'public class TextUtils {\n' + methods + '}\n'}
    return sources, {'Cursor': dict(ids=IDS, base=BASE, source=CALLER)}


def build(directory):
    # ReplacementSpan is a compile-only dependency of the unmodified methods.
    return values.build(directory, generate, compile_sdk=True)


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
