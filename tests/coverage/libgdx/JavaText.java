// Ordinary Java controls for the frontend used by the libGDX fixtures.
class JavaText {
    // This legal Java name must not intercept primitive array allocation.
    static class Array {
        Array(int ignored) {
        }
    }
    static class Sequence implements CharSequence {
        String text;
        Sequence(String value) {
            text = value;
        }
        public int length() {
            return text.length();
        }
        public char charAt(int index) {
            return text.charAt(index);
        }
        public CharSequence subSequence(int start, int end) {
            return text.substring(start, end);
        }
        public String toString() {
            return text;
        }
    }
    static int select(Object value) {
        return 1;
    }
    static int select(CharSequence value) {
        return 2;
    }
    static int select(String value) {
        return 3;
    }
    static int sequenceOnly(Object value) {
        return 4;
    }
    static int sequenceOnly(CharSequence value) {
        return 5;
    }
    public static void main(String[] args) {
        String text = "á😀Z";
        System.out.println(text.length());
        System.out.println((int) text.charAt(1));
        System.out.println(text.charAt(2) + 3);
        System.out.println(2 * text.charAt(0));
        CharSequence seq = text;
        System.out.println(seq.length());
        System.out.println((int) seq.charAt(2));
        System.out.println(seq.subSequence(1, 3).toString());
        System.out.println(select(text));
        System.out.println(select(seq));
        System.out.println(sequenceOnly(text));
        CharSequence custom = new Sequence(text);
        System.out.println(custom.length());
        System.out.println((int) custom.charAt(1));
        System.out.println(custom.subSequence(1, 3).toString());
        char[] units = new char[4];
        units[1] = text.charAt(2);
        System.out.println(units.length * 100000 + units[0] + units[1]);
        boolean[] flags = new boolean[2];
        System.out.println(flags[0]);
        try {
            text.charAt(-1);
            System.out.println(-1);
        } catch (Exception e) {
            System.out.println(7);
        }
        try {
            seq.charAt(4);
            System.out.println(-1);
        } catch (Exception e) {
            System.out.println(8);
        }
        try {
            seq.subSequence(3, 1);
            System.out.println(-1);
        } catch (Exception e) {
            System.out.println(9);
        }
        try {
            char[] invalid = new char[-1];
            System.out.println(invalid.length);
        } catch (Exception e) {
            System.out.println(10);
        }
    }
}
