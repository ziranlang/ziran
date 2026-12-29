import android.text.TextUtils;

public class TextOperations {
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
        StringBuilder b = new StringBuilder();
        for (int i = 0; i < 501; i++) {
            b.append("a");
        }
        b.append("XYZ");
        System.out.println(TextUtils.indexOf(b, 'X', 0, 504));
        System.out.println(TextUtils.lastIndexOf(b, 'a', 0, 503));
        System.out.println(TextUtils.indexOf(b, "aaXY", 3, 504));
    }
}
