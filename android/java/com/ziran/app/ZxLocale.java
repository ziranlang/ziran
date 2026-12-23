package com.ziran.app;

import android.os.Build;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Answers the LOCALE builtin from the system's locale data. The runtime loads this
 * class at the first question, so an app without languages never does.
 */
final class ZxLocale {
    /** The operations by their numbers in the ZX specification. */
    interface Data {
        String tag(
            String text, String language, String script, String region, String[] types);
        String part(String tag, int part);
        String type(String tag, String key);
        String likely(String tag, boolean add);
        String available(String tag);
        String[] defaults(String tag);
        String[] values(int kind);
        String zone(String name);
        String pattern(String tag, String skeleton);
        String pattern(String tag, int date, int time);
        String skeleton(String pattern);
        LocaleText date(String tag, String pattern, String zone, double time);
        LocaleText dates(
            String tag, String skeleton, String zone, double start, double end);
        Numbers numbers(String tag, String skeleton);
        int currencyDigits(String code);
        String plural(String tag, int kind, String skeleton, double value);
        String[] plurals(String tag, int kind);
        LocaleText list(String tag, int kind, int width, String[] items);
        LocaleText relative(
            String tag, int width, int unit, double amount, boolean words);
        String name(
            String tag, int kind, String code, int field, int width, boolean standard);
        int compare(String tag, String left, String right, int[] options);
        double[] boundary(String tag, int kind, String text, int index);
        String normalize(int form, String text);
    }

    /**
     * Writes numbers in one way. The value is a Double or a String of decimal digits.
     */
    interface Numbers {
        LocaleText format(Object value);
    }

    private static final int KEPT = 8;
    private static final Map<String, Numbers> numbers =
        new LinkedHashMap<String, Numbers>(KEPT, 1, true) {
            @Override
            protected boolean removeEldestEntry(Map.Entry<String, Numbers> eldest) {
                return size() > KEPT;
            }
        };
    private static Data data;

    private ZxLocale() {
    }

    private static String text(Object[] operands, int at) {
        return at < operands.length ? (String) operands[at] : null;
    }

    private static int number(Object[] operands, int at) {
        return ((Double) operands[at]).intValue();
    }

    /**
     * Null is undefined: an operand that the data rejects. Otherwise a String, a
     *  Double, an array of either, or an Object[] of a text and the int[] of its parts.
     */
    static synchronized Object answer(int operation, Object[] operands) {
        if (data == null) {
            data = Build.VERSION.SDK_INT >= 24
                ? new IcuLocale()
                : new JavaLocale(
                      android.text.format.DateFormat::getBestDateTimePattern);
        }
        try {
            Object answer = answer(data, operation, operands);
            if (answer instanceof LocaleText) {
                LocaleText text = (LocaleText) answer;
                return new Object[] {text.text, text.runs};
            }
            return answer;
        } catch (IllegalArgumentException rejected) {
            return null;
        } catch (RuntimeException rejected) {
            // ICU has a class of its own for malformed tags.
            if (rejected.getClass().getSimpleName().equals(
                    "IllformedLocaleException")) {
                return null;
            }
            throw rejected;
        }
    }

    private static LocaleText number(
        Data data, String tag, String skeleton, Object[] operands) {
        String key = tag + '\n' + skeleton;
        Numbers format = numbers.get(key);
        if (format == null) {
            format = data.numbers(tag, skeleton);
            numbers.put(key, format);
        }
        LocaleText text = format.format(operands[2]);
        return operands.length > 3 && operands[3] != null
            ? LocaleText.range(text, format.format(operands[3]))
            : text;
    }

    static Object answer(Data data, int operation, Object[] operands) {
        String first = operands.length > 0 && operands[0] instanceof String
            ? (String) operands[0]
            : null;
        switch (operation) {
            case 0:
                return null;
            case 1:
                return data.tag(first, text(operands, 1), text(operands, 2),
                    text(operands, 3),
                    operands.length > 4 && operands[4] != null ? (String[]) operands[4]
                                                               : new String[0]);
            case 2:
                return operands[1] instanceof String
                    ? data.type(first, text(operands, 1))
                    : data.part(first, number(operands, 1));
            case 3:
                return data.likely(first, number(operands, 1) != 0);
            case 4:
                return data.available(first);
            case 5:
                return data.defaults(first);
            case 6:
                return data.values(number(operands, 0));
            case 7:
                return (double) data.currencyDigits(first);
            case 8:
                return data.zone(first);
            case 9:
                return number(data, first, text(operands, 1), operands);
            case 10:
                return data.pattern(first, text(operands, 1));
            case 11:
                return data.pattern(first, number(operands, 1), number(operands, 2));
            case 12:
                return data.skeleton(first);
            case 13:
                return data.date(
                    first, text(operands, 1), text(operands, 2), (Double) operands[3]);
            case 14:
                return data.dates(first, text(operands, 1), text(operands, 2),
                    (Double) operands[3], (Double) operands[4]);
            case 17:
                return data.plural(first, number(operands, 1), text(operands, 2),
                    // Most languages give a range the form of its end.
                    (Double)
                        operands[operands.length > 4 && operands[4] != null ? 4 : 3]);
            case 18:
                return data.plurals(first, number(operands, 1));
            case 15:
                return data.list(first, number(operands, 1), number(operands, 2),
                    (String[]) operands[3]);
            case 16:
                return data.relative(first, number(operands, 1), number(operands, 2),
                    (Double) operands[3], number(operands, 4) != 0);
            case 19:
                boolean field = operands[2] instanceof Double;
                return data.name(first, number(operands, 1),
                    field ? null : text(operands, 2), field ? number(operands, 2) : 0,
                    number(operands, 3), number(operands, 4) != 0);
            case 20:
                return (double) data.compare(first, text(operands, 1),
                    text(operands, 2),
                    new int[] {number(operands, 3), number(operands, 4),
                        number(operands, 5), number(operands, 6)});
            case 21:
                double index = (Double) operands[3];
                if (!(index >= 0 && index < text(operands, 2).length())) {
                    return null;
                }
                return data.boundary(
                    first, number(operands, 1), text(operands, 2), (int) index);
            case 22:
                return data.normalize(number(operands, 0), text(operands, 1));
            default:
                throw new UnsupportedOperationException("this part of Intl");
        }
    }
}
