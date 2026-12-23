package com.ziran.app;

import java.math.BigDecimal;
import java.math.RoundingMode;
import java.text.AttributedCharacterIterator;
import java.text.DecimalFormat;
import java.text.DecimalFormatSymbols;
import java.text.NumberFormat;
import java.util.Currency;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * Numbers of the LOCALE builtin over java.text, for Android 5 and 6. The words of
 *  compact numbers and of units are English there.
 */
final class JavaNumbers implements ZxLocale.Numbers {
    private static final Map<Object, Integer> FIELDS = new HashMap<>();
    static {
        FIELDS.put(NumberFormat.Field.INTEGER, 1);
        FIELDS.put(NumberFormat.Field.FRACTION, 2);
        FIELDS.put(NumberFormat.Field.DECIMAL_SEPARATOR, 3);
        FIELDS.put(NumberFormat.Field.GROUPING_SEPARATOR, 7);
        FIELDS.put(NumberFormat.Field.CURRENCY, 8);
        FIELDS.put(NumberFormat.Field.PERCENT, 9);
        FIELDS.put(NumberFormat.Field.SIGN, 11);
    }
    private static final int PLUS = 15, INFINITY = 16, NOT_A_NUMBER = 17;
    private final NumberSkeleton skeleton;
    private final DecimalFormat format;
    private final String positive, negative, symbol;
    private final char minus;
    private final int least, most;

    JavaNumbers(Locale locale, String text) {
        skeleton = new NumberSkeleton(text);
        boolean currency = skeleton.style.equals("currency");
        format = (DecimalFormat) (currency ? NumberFormat.getCurrencyInstance(locale)
                : skeleton.style.equals("percent")
                ? NumberFormat.getPercentInstance(locale)
                : NumberFormat.getInstance(locale));
        if (currency) {
            Currency money = Currency.getInstance(skeleton.code);
            format.setCurrency(money);
            DecimalFormatSymbols symbols = format.getDecimalFormatSymbols();
            symbols.setCurrency(money);
            symbols.setCurrencySymbol(skeleton.width.equals("iso-code")
                    ? skeleton.code
                    : money.getSymbol(locale));
            format.setDecimalFormatSymbols(symbols);
            int digits = Math.max(money.getDefaultFractionDigits(), 0);
            format.setMinimumFractionDigits(digits);
            format.setMaximumFractionDigits(digits);
        }
        least = format.getMinimumFractionDigits();
        most = format.getMaximumFractionDigits();
        format.setRoundingMode(RoundingMode.HALF_EVEN);
        format.setMinimumIntegerDigits(skeleton.integerDigits);
        format.setGroupingUsed(!skeleton.group.equals("off"));
        if (skeleton.style.equals("percent") && !skeleton.hundredfold) {
            format.setMultiplier(1);
        }
        minus = format.getDecimalFormatSymbols().getMinusSign();
        symbol = currency ? format.getDecimalFormatSymbols().getCurrencySymbol() : "";
        // A code stands apart from the number, a symbol such as $ need not.
        String space = skeleton.width.equals("iso-code") ? "\u00a0" : "";
        positive = apart(format.getPositivePrefix(), space);
        String below = apart(format.getNegativePrefix(), space);
        negative = below.indexOf(minus) >= 0 ? below : minus + positive;
    }

    private String apart(String prefix, String space) {
        return !symbol.isEmpty() && prefix.endsWith(symbol) ? prefix + space : prefix;
    }

    private static int field(AttributedCharacterIterator.Attribute field) {
        Integer number = FIELDS.get(field);
        return number == null ? 0 : number;
    }

    @Override
    public LocaleText format(Object value) {
        double number = value instanceof Double ? (Double) value : 0;
        boolean strange = Double.isNaN(number) || Double.isInfinite(number);
        BigDecimal shown = BigDecimal.ZERO;
        int power = 0;
        boolean below = number < 0;
        if (!strange) {
            BigDecimal exact = new BigDecimal(value.toString());
            boolean hundredfold =
                skeleton.style.equals("percent") && skeleton.hundredfold;
            below = exact.signum() < 0 || (exact.signum() == 0 && 1 / number < 0);
            BigDecimal scaled = hundredfold ? exact.movePointRight(2) : exact;
            power = EnglishText.power(skeleton.notation, exact);
            shown = shorten(scaled.movePointLeft(power));
            int next = EnglishText.power(skeleton.notation, shown);
            if (next > 0 && power + next <= EnglishText.MOST) {
                // Rounding made it one digit longer.
                power += next;
                shown = shorten(scaled.movePointLeft(power));
            }
            format.setMinimumFractionDigits(shown.scale());
            format.setMaximumFractionDigits(shown.scale());
            if (hundredfold) {
                shown = shown.movePointLeft(2);
            }
        }
        boolean zero = !strange && shown.signum() == 0;
        boolean sign = skeleton.shows(below, zero);
        String signed = sign ? negative.replace(minus, below ? minus : '+') : positive;
        format.setPositivePrefix(signed);
        format.setNegativePrefix(signed);
        LocaleText text =
            LocaleText.of(format.formatToCharacterIterator(
                              strange ? (Object) Math.abs(number) : shown.abs()),
                JavaNumbers::field);
        int[] units = text.units();
        int money = symbol.isEmpty() ? -1 : text.text.indexOf(symbol);
        for (int i = 0; money >= 0 && i < symbol.length(); i++) {
            units[money + i] = 8;
        }
        for (int i = 0; i < units.length; i++) {
            char c = text.text.charAt(i);
            if (units[i] == 0 || units[i] == 11) {
                units[i] = c == '+' ? PLUS : c == minus ? 11 : units[i];
            } else if (strange && units[i] == 1) {
                units[i] = Double.isNaN(number) ? NOT_A_NUMBER : INFINITY;
            }
        }
        text = LocaleText.of(text.text, units);
        if (!skeleton.notation.isEmpty() && !strange) {
            text = EnglishText.notation(text, skeleton.notation, power);
        }
        return skeleton.style.equals("unit")
            ? EnglishText.unit(text, skeleton.code, Math.abs(number) == 1)
            : text;
    }

    private BigDecimal shorten(BigDecimal value) {
        if (!skeleton.notation.startsWith("compact-") || skeleton.mostFraction >= 0
            || skeleton.mostDigits >= 0 || skeleton.increment != null) {
            return skeleton.round(value, least, most);
        }
        // Two digits, or all of a whole number.
        int whole = value.precision() - value.scale();
        BigDecimal shown =
            value.setScale(Math.max(2 - whole, 0), RoundingMode.HALF_EVEN);
        shown = shown.signum() == 0 ? BigDecimal.ZERO : shown.stripTrailingZeros();
        return shown.setScale(Math.max(shown.scale(), 0));
    }

    /** Android 5 and 6 have no plural rules for apps, so these are the English ones. */
    static String plural(int kind, double value) {
        if (kind == 0) {
            return value == 1 ? "one" : "other";
        }
        double tens = Math.abs(value) % 100, ones = tens % 10;
        return tens >= 11 && tens <= 13 ? "other"
            : ones == 1                 ? "one"
            : ones == 2                 ? "two"
            : ones == 3                 ? "few"
                                        : "other";
    }
}
