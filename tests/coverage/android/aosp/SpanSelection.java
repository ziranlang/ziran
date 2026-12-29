import android.text.Selection;
import android.text.SpannableString;
import android.text.SpannedString;
import android.text.TextUtils;

public class SpanSelection {
    static boolean same(Object a, Object b) {
        return a == b;
    }
    static String range(CharSequence s) {
        return Selection.getSelectionStart(s) + "/" + Selection.getSelectionEnd(s);
    }
    static String tags(Object[] spans) {
        String result = "";
        for (Object tag : spans)
            result += "[" + tag + "]";
        return result;
    }
    static int exercise(SpannableString s) {
        int result = 0;
        for (int i = 0; i < 64; i++) {
            Selection.setSelection(s, 1, 3);
            Selection.extendToParagraphEnd(s);
            result +=
                Selection.getSelectionEnd(s) + s.getSpans(1, 4, Object.class).length;
        }
        return result;
    }
    public static void main(String[] args) {
        SpannableString s = new SpannableString("a𐐀b\n茶\n\nlast");
        System.out.println(range(s));
        System.out.println(s.length());
        System.out.println((int) s.charAt(2));
        System.out.println(s.toString().indexOf("茶"));
        char[] chars = {'-', '-', '-', '-', '-'};
        s.getChars(1, 4, chars, 1);
        System.out.println(new String(chars));
        s.setSpan("low", 1, 5, 17);
        s.setSpan("high", 2, 7, 131106);
        s.setSpan("point", 5, 5, 34);
        System.out.println(tags(s.getSpans(5, 5, Object.class)));
        System.out.println(tags(s.getSpans(0, 12, Object.class)));
        System.out.println(s.getSpanStart("low"));
        System.out.println(s.getSpanEnd("high"));
        System.out.println(s.getSpanFlags("high"));
        System.out.println(s.nextSpanTransition(1, 12, String.class));
        System.out.println(s.subSequence(1, 4).toString());
        System.out.println(same(SpannableString.valueOf(s), s));
        System.out.println(s.hashCode());
        SpannedString frozen = new SpannedString(s);
        System.out.println(tags(frozen.getSpans(0, 12, Object.class)));
        System.out.println(s.equals(frozen));
        System.out.println(frozen.equals(s));
        System.out.println(frozen.length());
        System.out.println((int) frozen.charAt(5));
        System.out.println(frozen.toString().indexOf("last"));
        frozen.getChars(8, 12, chars, 0);
        System.out.println(new String(chars));
        System.out.println(frozen.hashCode());
        System.out.println(same(SpannedString.valueOf(frozen), frozen));
        System.out.println(frozen.subSequence(8, 12).toString());
        System.out.println(tags(frozen.getSpans(5, 6, String.class)));
        System.out.println(frozen.nextSpanTransition(2, 12, null));
        System.out.println(frozen.getSpanStart("high"));
        System.out.println(frozen.getSpanEnd("low"));
        System.out.println(frozen.getSpanFlags("point"));
        s.removeSpan("low");
        System.out.println(s.getSpanStart("low") + "/" + frozen.getSpanStart("low")
            + "/" + s.equals(frozen));
        SpannableString dest = new SpannableString("abcdef");
        TextUtils.copySpansFrom(frozen, 2, 6, String.class, dest, 1);
        System.out.println(tags(dest.getSpans(0, 6, Object.class))
            + dest.getSpanStart("low") + "/" + dest.getSpanEnd("high"));
        System.out.println(Selection.getSelectionStart("plain"));
        System.out.println(Selection.getSelectionEnd(s));
        Selection.setSelection(s, 9, 2);
        System.out.println(range(s));
        System.out.println(s.getSpanFlags(Selection.SELECTION_START));
        System.out.println(s.getSpanFlags(Selection.SELECTION_END));
        CharSequence snapshot = TextUtils.stringOrSpannedString(s);
        Selection.setSelection(s, 5);
        System.out.println(range(s));
        System.out.println(range(snapshot) + "/"
            + same(frozen, TextUtils.stringOrSpannedString(frozen)));
        Selection.extendSelection(s, 8);
        System.out.println(range(s));
        System.out.println(Selection.extendToParagraphStart(s) + "/" + range(s));
        System.out.println(Selection.extendToParagraphEnd(s) + "/" + range(s));
        Selection.selectAll(s);
        System.out.println(range(s) + "/" + Selection.extendToParagraphEnd(s));
        Selection.removeSelection(s);
        System.out.println(range(s) + "/" + exercise(s));
    }
}
