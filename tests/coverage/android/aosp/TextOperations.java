import android.text.TextUtils;
import java.util.ArrayList;
import java.util.regex.Pattern;

public class TextOperations {
    private static StringBuilder longText() {
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < 501; i++) {
            b.append("a");
        }
        b.append("XYZ");
        return b;
    }

    private static String fields(String[] parts) {
        StringBuilder result = new StringBuilder();
        result.append(parts.length);
        for (String part : parts) {
            result.append("[").append(part).append("]");
        }
        return result.toString();
    }

    public static void main(String[] args) {
        System.out.println(TextUtils.isEmpty(null));
        System.out.println(TextUtils.isEmpty(""));
        System.out.println(TextUtils.isEmpty(" "));
        System.out.println(TextUtils.equals(null, null));
        System.out.println(TextUtils.equals(null, ""));
        System.out.println(TextUtils.equals(new StringBuilder("aé"), "aé"));
        System.out.println(TextUtils.equals("aA", "aa"));
        System.out.println(TextUtils.getTrimmedLength(" \tA B\n "));
        System.out.println(TextUtils.getTrimmedLength(" x "));
        System.out.println(TextUtils.getTrimmedLength("\t  "));
        System.out.println(TextUtils.htmlEncode("a<&>'\"é"));
        System.out.println(TextUtils.substring(new StringBuilder("01234"), 1, 4));
        char[] dest = new char[] {'a', 'b', 'c', 'd'};
        TextUtils.getChars("XYZ", 1, 3, dest, 1);
        System.out.println(new String(dest));
        String text = "ababaé";
        System.out.println(TextUtils.indexOf(text, 'b'));
        System.out.println(TextUtils.indexOf(text, 'b', 2));
        System.out.println(TextUtils.indexOf(text, 'a', 1, 2));
        System.out.println(TextUtils.indexOf(text, 'a', 2, 3));
        System.out.println(TextUtils.indexOf(text, "aba"));
        System.out.println(TextUtils.indexOf(text, "aba", 1));
        System.out.println(TextUtils.indexOf(text, "aba", 1, 4));
        System.out.println(TextUtils.indexOf(text, "", 9, 9));
        System.out.println(TextUtils.indexOf(text, "aé", 1, 6));
        System.out.println(TextUtils.lastIndexOf(text, 'b'));
        System.out.println(TextUtils.lastIndexOf(text, 'a', -1));
        System.out.println(TextUtils.lastIndexOf(text, 'b', 1, 2));
        System.out.println(TextUtils.lastIndexOf(text, 'b', 2, 1));
        System.out.println(TextUtils.lastIndexOf(text, 'a', 4, 99));
        System.out.println(TextUtils.regionMatches(text, 2, "Xaba", 1, 3));
        System.out.println(TextUtils.regionMatches(text, 0, "aBa", 0, 3));
        StringBuilder b = longText();
        System.out.println(TextUtils.indexOf(b, 'X', 0, 504));
        System.out.println(TextUtils.lastIndexOf(b, 'a', 0, 503));
        System.out.println(TextUtils.indexOf(b, "aaXY", 3, 504));
        System.out.println(TextUtils.join(",", new Object[0]));
        System.out.println(TextUtils.join("·", new Object[] {"é", null, "東京", 42}));
        System.out.println(TextUtils.join(null, new String[] {"α", "β"}));
        System.out.println(TextUtils.join("", new String[] {"x", "🚀"}));
        ArrayList<String> words = new ArrayList<String>();
        System.out.println(TextUtils.join("-", words));
        words.add("雪");
        words.add(null);
        words.add("é");
        System.out.println(TextUtils.join(new StringBuilder(" → "), words));
        System.out.println(fields(TextUtils.split("", ",")));
        System.out.println(fields(TextUtils.split(",é,,雪,", ",")));
        System.out.println(fields(TextUtils.split("a.b..", "\\.")));
        System.out.println(fields(TextUtils.split("αβ", "")));
        System.out.println(fields(TextUtils.split("abc", "x")));
        Pattern separators = Pattern.compile("[,:]+");
        System.out.println(fields(TextUtils.split("", separators)));
        System.out.println(fields(TextUtils.split(":α,,東京:", separators)));
        System.out.println(fields(TextUtils.split("a雪b雪", Pattern.compile("雪"))));
    }
}
