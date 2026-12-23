package com.ziran.app;

import java.math.BigDecimal;

/** What Android 5 and 6 cannot say in the language of the user, in English. */
final class EnglishText {
    private static final int ELEMENT = 18, COMPACT = 13, EXPONENT_SYMBOL = 4,
                             EXPONENT_SIGN = 5, EXPONENT = 6, UNIT = 12;
    private static final String[] UNITS = {
        "year", "quarter", "month", "week", "day", "hour", "minute", "second"};

    /** The power of the largest word, a trillion. */
    static final int MOST = 12;

    private EnglishText() {
    }

    /** Text whose added parts all have one field. */
    static LocaleText add(LocaleText start, String more, int field) {
        int[] units = new int[start.text.length() + more.length()];
        System.arraycopy(start.units(), 0, units, 0, start.text.length());
        for (int i = start.text.length(); i < units.length; i++) {
            units[i] = field;
        }
        return LocaleText.of(start.text + more, units);
    }

    static LocaleText list(int kind, String[] items) {
        LocaleText text = LocaleText.of("", new int[0]);
        String word = kind == 0 ? "and " : kind == 1 ? "or " : "";
        for (int i = 0; i < items.length; i++) {
            String between = i == 0             ? ""
                : i + 1 < items.length          ? ", "
                : items.length > 2 || kind == 2 ? ", " + word
                                                : " " + word;
            text = add(add(text, between, 0), items[i], ELEMENT);
        }
        return text;
    }

    static LocaleText relative(
        int unit, double amount, boolean words, ZxLocale.Numbers numbers) {
        boolean past = amount < 0 || (amount == 0 && 1 / amount < 0);
        double size = Math.abs(amount);
        String name = UNITS[unit];
        if (words && size <= 1 && size == Math.rint(size)) {
            String near = unit == 4      ? size == 0 ? "today"
                         : past                      ? "yesterday"
                                                     : "tomorrow"
                : unit == 7 && size == 0 ? "now"
                : size == 0              ? "this " + name
                : unit < 4               ? (past ? "last " : "next ") + name
                                         : null;
            if (near != null) {
                return LocaleText.of(near, new int[near.length()]);
            }
        }
        LocaleText text = LocaleText.of(past ? "" : "in ", new int[past ? 0 : 3]);
        LocaleText number = numbers.format(size);
        int[] own = number.units();
        for (int i = 0; i < own.length; i++) {
            text = add(text, number.text.substring(i, i + 1), own[i]);
        }
        return add(text, " " + name + (size == 1 ? "" : "s") + (past ? " ago" : ""), 0);
    }

    /** The power of ten that NOTATION takes out of a number. */
    static int power(String notation, BigDecimal value) {
        if (value.signum() == 0 || notation.isEmpty()) {
            return 0;
        }
        int digits = value.precision() - value.scale() - 1;
        return notation.equals("scientific") ? digits
            : notation.equals("engineering")
            ? (int) Math.floor(digits / 3.0) * 3
            : Math.max(0, Math.min(digits / 3 * 3, MOST));
    }

    static LocaleText notation(LocaleText number, String notation, int power) {
        if (notation.equals("compact-short")) {
            String mark = power == 0 ? "" : "KMBT".substring(power / 3 - 1, power / 3);
            return add(number, mark, COMPACT);
        }
        if (notation.equals("compact-long")) {
            String[] words = {"", "thousand", "million", "billion", "trillion"};
            return power == 0 ? number
                              : add(add(number, " ", 0), words[power / 3], COMPACT);
        }
        LocaleText text = add(number, "E", EXPONENT_SYMBOL);
        return add(power < 0 ? add(text, "-", EXPONENT_SIGN) : text,
            String.valueOf(Math.abs(power)), EXPONENT);
    }

    static LocaleText unit(LocaleText number, String unit, boolean one) {
        String name = unit.replace("-per-", " per ").replace('-', ' ');
        int per = name.indexOf(" per ");
        String many =
            one || name.equals("percent") || name.equals("celsius") ? "" : "s";
        name =
            per < 0 ? name + many : name.substring(0, per) + many + name.substring(per);
        return add(add(number, " ", 0), name, UNIT);
    }
}
