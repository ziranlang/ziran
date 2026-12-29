import android.text.TextUtils;

@SuppressWarnings("deprecation")
public class TextClassification {
    public static void main(String[] args) {
        System.out.println(TextUtils.isGraphic(' '));
        System.out.println(TextUtils.isGraphic('é'));
        System.out.println(TextUtils.isGraphic('\n'));
        System.out.println(TextUtils.isGraphic('\u200d'));
        System.out.println(TextUtils.isGraphic('\u0301'));
        System.out.println(TextUtils.isGraphic('\ud800'));
        System.out.println(TextUtils.isGraphic(""));
        System.out.println(TextUtils.isGraphic(" \t\n\u00a0\u200d\u2028\u2029"));
        System.out.println(TextUtils.isGraphic("\u0378"));
        System.out.println(TextUtils.isGraphic("  🚀"));
        System.out.println(TextUtils.isGraphic(new StringBuilder("\t日")));
        System.out.println(TextUtils.isDigitsOnly(""));
        System.out.println(TextUtils.isDigitsOnly("0123456789"));
        System.out.println(TextUtils.isDigitsOnly("12.5"));
        System.out.println(TextUtils.isDigitsOnly("٠١२３𝟡"));
        System.out.println(TextUtils.isDigitsOnly("123²"));
        System.out.println(TextUtils.isDigitsOnly(new StringBuilder("𝟠9")));
        System.out.println(TextUtils.isDigitsOnly("\u200d"));
        int chars = TextUtils.CAP_MODE_CHARACTERS;
        int words = TextUtils.CAP_MODE_WORDS;
        int sentences = TextUtils.CAP_MODE_SENTENCES;
        System.out.println(TextUtils.getCapsMode("", -1, chars | words));
        System.out.println(TextUtils.getCapsMode("", 0, sentences));
        System.out.println(TextUtils.getCapsMode("word", 4, chars | words));
        System.out.println(TextUtils.getCapsMode("word ", 5, words));
        System.out.println(TextUtils.getCapsMode("word ", 5, sentences));
        System.out.println(TextUtils.getCapsMode("word!", 5, sentences));
        System.out.println(TextUtils.getCapsMode("done. ", 6, sentences));
        System.out.println(TextUtils.getCapsMode("A.B. ", 5, sentences));
        System.out.println(TextUtils.getCapsMode("Hi!） （", 6, chars | sentences));
        System.out.println(TextUtils.getCapsMode("a\n\t\"", 4, words | sentences));
        System.out.println(
            TextUtils.getCapsMode(new StringBuilder("Go? "), 4, sentences));
        System.out.println(TextUtils.getCapsMode("x", 100, chars));
    }
}
