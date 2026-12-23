package com.ziran.app;

import android.icu.text.CompactDecimalFormat;
import android.icu.text.DecimalFormat;
import android.icu.text.DecimalFormatSymbols;
import android.icu.text.MeasureFormat;
import android.icu.text.NumberFormat;
import android.icu.text.PluralRules;
import android.icu.util.Currency;
import android.icu.util.Measure;
import android.icu.util.MeasureUnit;
import android.icu.util.ULocale;
import android.os.Build;
import java.math.BigDecimal;
import java.text.AttributedCharacterIterator;
import java.text.FieldPosition;
import java.util.HashMap;
import java.util.Map;

/** Numbers and plurals of the LOCALE builtin over the system's ICU, from Android 7. */
final class IcuNumbers implements ZxLocale.Numbers {
    private static final Map<Object, Integer> FIELDS = new HashMap<>();
    static {
        FIELDS.put(NumberFormat.Field.INTEGER, 1);
        FIELDS.put(NumberFormat.Field.FRACTION, 2);
        FIELDS.put(NumberFormat.Field.DECIMAL_SEPARATOR, 3);
        FIELDS.put(NumberFormat.Field.EXPONENT_SYMBOL, 4);
        FIELDS.put(NumberFormat.Field.EXPONENT_SIGN, 5);
        FIELDS.put(NumberFormat.Field.EXPONENT, 6);
        FIELDS.put(NumberFormat.Field.GROUPING_SEPARATOR, 7);
        FIELDS.put(NumberFormat.Field.CURRENCY, 8);
        FIELDS.put(NumberFormat.Field.PERCENT, 9);
        FIELDS.put(NumberFormat.Field.PERMILLE, 10);
        FIELDS.put(NumberFormat.Field.SIGN, 11);
    }

    private static final int INFINITY = 16, NOT_A_NUMBER = 17, UNIT = 12, COMPACT = 13,
                             PLUS = 15, MINUS = 11, CURRENCY = 8;
    private final NumberSkeleton skeleton;
    private final DecimalFormat format;
    private final MeasureFormat unitFormat;
    private final MeasureUnit unit;
    private final String minus, plus, positive, negative;
    private final int least, most;

    IcuNumbers(ULocale locale, String text) {
        skeleton = new NumberSkeleton(text);
        NumberFormat made;
        if (skeleton.notation.startsWith("compact-")) {
            made = CompactDecimalFormat.getInstance(locale,
                skeleton.notation.endsWith("long")
                    ? CompactDecimalFormat.CompactStyle.LONG
                    : CompactDecimalFormat.CompactStyle.SHORT);
        } else if (!skeleton.notation.isEmpty()) {
            made = NumberFormat.getScientificInstance(locale);
        } else if (skeleton.style.equals("percent")) {
            made = NumberFormat.getPercentInstance(locale);
        } else if (skeleton.style.equals("currency")) {
            made = NumberFormat.getInstance(locale,
                skeleton.width.equals("iso-code") ? NumberFormat.ISOCURRENCYSTYLE
                    : skeleton.width.equals("full-name")
                    ? NumberFormat.PLURALCURRENCYSTYLE
                    : skeleton.accounting ? NumberFormat.ACCOUNTINGCURRENCYSTYLE
                                          : NumberFormat.CURRENCYSTYLE);
            made.setCurrency(Currency.getInstance(skeleton.code));
        } else {
            made = NumberFormat.getInstance(locale);
        }
        format = (DecimalFormat) made;
        least = format.getMinimumFractionDigits();
        most = format.getMaximumFractionDigits();
        format.setRoundingMode(BigDecimal.ROUND_UNNECESSARY);
        format.setMinimumIntegerDigits(skeleton.integerDigits);
        if (skeleton.group.equals("off")) {
            format.setGroupingUsed(false);
        }
        if (skeleton.style.equals("percent") && !skeleton.hundredfold) {
            format.setMultiplier(1);
        }
        if (skeleton.notation.equals("engineering")) {
            format.setMaximumIntegerDigits(3);
            format.setMinimumIntegerDigits(1);
        }
        minus = signs(format.getDecimalFormatSymbols(), false);
        plus = signs(format.getDecimalFormatSymbols(), true);
        positive = apart(format.getPositivePrefix());
        negative = apart(format.getNegativePrefix());
        unit = skeleton.style.equals("unit") ? unit(skeleton.code) : null;
        unitFormat = unit == null
            ? null
            : MeasureFormat.getInstance(locale,
                  skeleton.width.equals("full-name") ? MeasureFormat.FormatWidth.WIDE
                      : skeleton.width.equals("narrow")
                      ? MeasureFormat.FormatWidth.NARROW
                      : MeasureFormat.FormatWidth.SHORT,
                  format);
    }

    /** A currency's code stands apart from the number, which older data leaves out. */
    private String apart(String prefix) {
        return skeleton.style.equals("currency") && skeleton.width.equals("iso-code")
                && prefix.endsWith(skeleton.code)
            ? prefix + "\u00a0"
            : prefix;
    }

    /** Right-to-left languages have a mark beside the sign, which Android 7 drops. */
    private static String signs(DecimalFormatSymbols symbols, boolean plus) {
        if (Build.VERSION.SDK_INT >= 28) {
            return plus ? symbols.getPlusSignString() : symbols.getMinusSignString();
        }
        return String.valueOf(plus ? symbols.getPlusSign() : symbols.getMinusSign());
    }

    private static MeasureUnit unit(String name) {
        for (MeasureUnit unit : MeasureUnit.getAvailable()) {
            if (unit.getSubtype().equals(name)) {
                return unit;
            }
        }
        return null;
    }

    static int field(AttributedCharacterIterator.Attribute field) {
        Integer number = FIELDS.get(field);
        return number == null ? 0 : number;
    }

    /** VALUE is a Double or a String of decimal digits. */
    @Override
    public LocaleText format(Object value) {
        double number = value instanceof Double ? (Double) value : 0;
        if (Double.isNaN(number) || Double.isInfinite(number)) {
            return special(number);
        }
        BigDecimal exact = value instanceof Double ? new BigDecimal(value.toString())
                                                   : new BigDecimal((String) value);
        boolean below = exact.signum() < 0 || 1 / number < 0 && exact.signum() == 0;
        Object rounded;
        if (skeleton.notation.isEmpty()) {
            boolean hundredfold =
                skeleton.style.equals("percent") && skeleton.hundredfold;
            BigDecimal shown = skeleton.round(
                hundredfold ? exact.movePointRight(2) : exact, least, most);
            format.setMinimumFractionDigits(shown.scale());
            format.setMaximumFractionDigits(shown.scale());
            rounded = hundredfold ? shown.movePointLeft(2) : shown;
        } else {
            // The exponent decides which digits stay, so the format rounds by itself.
            format.setRoundingMode(skeleton.rounding(exact).ordinal());
            if (skeleton.mostDigits >= 0) {
                format.setSignificantDigitsUsed(true);
                format.setMinimumSignificantDigits(skeleton.leastDigits);
                format.setMaximumSignificantDigits(skeleton.mostDigits);
            } else if (skeleton.mostFraction >= 0) {
                format.setMaximumFractionDigits(skeleton.mostFraction);
                format.setMinimumFractionDigits(skeleton.leastFraction);
            }
            rounded = exact;
        }
        boolean zero = ((BigDecimal) rounded).signum() == 0;
        sign(below, zero);
        Object shown = zero && below ? (Object) Double.valueOf(-0.0) : rounded;
        if (unit != null) {
            return measured(((BigDecimal) rounded));
        }
        LocaleText text = signed(
            LocaleText.of(format.formatToCharacterIterator(shown), IcuNumbers::field));
        return skeleton.style.equals("unit")
            ? EnglishText.unit(text, skeleton.code, Math.abs(number) == 1)
            : text;
    }

    private void sign(boolean below, boolean zero) {
        boolean shown = skeleton.shows(below, zero);
        String signed =
            negative.contains(minus) ? negative.replace(minus, plus) : plus + positive;
        format.setPositivePrefix(shown && !below ? signed : positive);
        format.setNegativePrefix(shown ? negative : positive);
    }

    /** Names the plus sign and what a compact number says besides digits. */
    private LocaleText signed(LocaleText parts) {
        int[] units = parts.units();
        for (int i = 0; i < units.length; i++) {
            char c = parts.text.charAt(i);
            if ((units[i] == 0 || units[i] == MINUS) && plus.indexOf(c) >= 0) {
                units[i] = PLUS;
            } else if (units[i] == 0 && minus.indexOf(c) >= 0) {
                units[i] = MINUS;
            } else if (units[i] == 0 && !Character.isSpaceChar(c)
                && skeleton.notation.startsWith("compact-")) {
                units[i] = COMPACT;
            } else if (units[i] == 0 && skeleton.style.equals("currency")
                && !Character.isSpaceChar(c) && "()\u200e\u200f\u061c".indexOf(c) < 0) {
                units[i] = CURRENCY;
            }
        }
        return LocaleText.of(parts.text, units);
    }

    private LocaleText special(double number) {
        sign(number < 0, false);
        String text = format.format(number);
        String symbol = Double.isNaN(number)
            ? format.getDecimalFormatSymbols().getNaN()
            : format.getDecimalFormatSymbols().getInfinity();
        int[] units = new int[text.length()];
        int at = text.indexOf(symbol);
        for (int i = Math.max(at, 0); at >= 0 && i < at + symbol.length(); i++) {
            units[i] = Double.isNaN(number) ? NOT_A_NUMBER : INFINITY;
        }
        return signed(LocaleText.of(text, units));
    }

    private LocaleText measured(BigDecimal value) {
        StringBuffer text = new StringBuffer();
        unitFormat.format(new Measure(value, unit), text, new FieldPosition(0));
        LocaleText number = signed(
            LocaleText.of(format.formatToCharacterIterator(value), IcuNumbers::field));
        String all = text.toString();
        int[] units = new int[all.length()], own = number.units();
        int at = all.indexOf(number.text);
        for (int i = 0; i < units.length; i++) {
            units[i] = at >= 0 && i >= at && i < at + own.length ? own[i - at]
                : Character.isSpaceChar(all.charAt(i))           ? 0
                                                                 : UNIT;
        }
        return LocaleText.of(all, units);
    }

    /** The value as the skeleton rounds it. */
    static double rounded(String skeleton, double value) {
        return Double.isNaN(value) || Double.isInfinite(value)
            ? value
            : new NumberSkeleton(skeleton)
                  .round(new BigDecimal(Double.toString(value)), 0, 6)
                  .doubleValue();
    }
}
