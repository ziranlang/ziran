package com.ziran.app;

import java.math.BigDecimal;
import java.math.MathContext;
import java.math.RoundingMode;

/**
 * What a number skeleton of Unicode asks for, such as "currency/EUR .00 sign-always".
 */
final class NumberSkeleton {
    /** "", percent, currency or unit, and the currency or the unit. */
    String style = "", code;
    /** compact-short, compact-long, scientific, engineering or "". */
    String notation = "";
    /** iso-code, narrow, short or full-name. */
    String width = "short";
    boolean accounting, hundredfold, stripZeros, preferMore, hasRule;
    /** off, auto, min2 or on-aligned. */
    String group = "auto";
    /** auto, always, never, except-zero or negative. */
    String sign = "auto";
    /** Null rounds a half toward the greater number, or the lesser without HALFUP. */
    private RoundingMode rounding = RoundingMode.HALF_UP;
    private boolean halfUp;
    int integerDigits = 1;
    /** −1 where the skeleton leaves it to the format. */
    int leastFraction = -1, mostFraction = -1, leastDigits = -1, mostDigits = -1;
    BigDecimal increment;

    NumberSkeleton(String skeleton) {
        for (String word : skeleton.split(" ")) {
            if (!word.isEmpty()) {
                read(word);
            }
        }
    }

    /** Whether the text of a number has a sign. */
    boolean shows(boolean below, boolean zero) {
        return sign.equals("never")      ? false
            : sign.equals("always")      ? true
            : sign.equals("except-zero") ? !zero
            : sign.equals("negative")    ? below && !zero
                                         : below;
    }

    private void read(String word) {
        int slash = word.indexOf('/');
        String stem = slash < 0 ? word : word.substring(0, slash);
        String value = slash < 0 ? "" : word.substring(slash + 1);
        if (stem.equals("percent")) {
            style = "percent";
        } else if (word.equals("scale/100")) {
            hundredfold = true;
        } else if (stem.equals("currency") || stem.equals("unit")) {
            style = stem;
            code = value;
        } else if (stem.startsWith("unit-width-")) {
            width = stem.substring(11);
        } else if (stem.startsWith("compact-") || stem.equals("scientific")
            || stem.equals("engineering")) {
            notation = stem;
        } else if (stem.startsWith("group-")) {
            group = stem.substring(6);
        } else if (stem.startsWith("sign-")) {
            sign = stem.substring(5);
            if (sign.startsWith("accounting")) {
                accounting = true;
                sign = sign.length() > 11 ? sign.substring(11) : "auto";
            }
        } else if (stem.startsWith("rounding-mode-")) {
            rounding = mode(stem.substring(14));
            halfUp = stem.endsWith("-ceiling");
        } else if (stem.equals("integer-width")) {
            integerDigits = count(value, '0');
        } else {
            precision(word);
        }
    }

    private static RoundingMode mode(String name) {
        switch (name) {
            case "ceiling":
                return RoundingMode.CEILING;
            case "floor":
                return RoundingMode.FLOOR;
            case "up":
                return RoundingMode.UP;
            case "down":
                return RoundingMode.DOWN;
            case "half-down":
                return RoundingMode.HALF_DOWN;
            case "half-even":
                return RoundingMode.HALF_EVEN;
            case "half-up":
                return RoundingMode.HALF_UP;
            default:
                return null;
        }
    }

    private static int count(String text, char mark) {
        int count = 0;
        for (int i = 0; i < text.length(); i++) {
            count += text.charAt(i) == mark ? 1 : 0;
        }
        return count;
    }

    /** Digits such as ".00##/@@#r/w". */
    private void precision(String word) {
        String[] rules = word.split("/");
        int at = 1;
        if (rules[0].equals("precision-increment")) {
            increment = new BigDecimal(rules[at++]);
            leastFraction = mostFraction = Math.max(increment.scale(), 0);
        } else if (rules[0].equals("precision-integer")) {
            leastFraction = mostFraction = 0;
        } else if (rules[0].startsWith(".")) {
            leastFraction = count(rules[0], '0');
            mostFraction = rules[0].length() - 1;
        } else {
            at = 0;
        }
        for (; at < rules.length; at++) {
            String rule = rules[at];
            if (rule.equals("w")) {
                stripZeros = true;
            } else if (rule.startsWith("@")) {
                leastDigits = count(rule, '@');
                mostDigits = leastDigits + count(rule, '#');
                hasRule = rule.endsWith("r") || rule.endsWith("s");
                preferMore = rule.endsWith("r");
            } else {
                throw new IllegalArgumentException("number skeleton: " + word);
            }
        }
    }

    RoundingMode rounding(BigDecimal value) {
        return rounding != null               ? rounding
            : halfUp == (value.signum() >= 0) ? RoundingMode.HALF_UP
                                              : RoundingMode.HALF_DOWN;
    }

    /**
     * The value rounded, which also gives the digits after its separator as its scale.
     */
    BigDecimal round(BigDecimal value, int defaultLeast, int defaultMost) {
        int least = mostFraction < 0 ? defaultLeast : leastFraction;
        int most = mostFraction < 0 ? defaultMost : mostFraction;
        RoundingMode rounding = rounding(value);
        BigDecimal result;
        if (increment != null) {
            result = value.divide(increment, 0, rounding).multiply(increment);
        } else if (mostDigits < 0) {
            result =
                value.setScale(Math.min(most, Math.max(value.scale(), 0)), rounding);
        } else {
            BigDecimal digits = value.round(new MathContext(mostDigits, rounding));
            if (hasRule && mostFraction >= 0) {
                BigDecimal places = value.setScale(
                    Math.min(most, Math.max(value.scale(), 0)), rounding);
                // The finer of the two has its last digit further right.
                int finer = value.precision() - value.scale() - mostDigits;
                boolean digitsFiner = value.signum() != 0 && -finer > most;
                boolean useDigits = digitsFiner == preferMore;
                result = useDigits ? digits : places;
                least = useDigits ? leastPlaces(digits) : least;
            } else {
                result = digits;
                least = leastPlaces(digits);
            }
        }
        result = result.signum() == 0 ? BigDecimal.ZERO : result.stripTrailingZeros();
        int scale = Math.max(Math.max(result.scale(), 0), least);
        return result.setScale(stripZeros && result.scale() <= 0 ? 0 : scale);
    }

    private int leastPlaces(BigDecimal digits) {
        int whole = digits.signum() == 0 ? 1 : digits.precision() - digits.scale();
        return Math.max(leastDigits - whole, 0);
    }
}
