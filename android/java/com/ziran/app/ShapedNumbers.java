package com.ziran.app;

import java.math.BigDecimal;

/** Compact and scientific numbers with a currency, a percent sign or a unit. */
final class ShapedNumbers implements ZxLocale.Numbers {
    interface Maker {
        ZxLocale.Numbers make(String skeleton);
    }

    private final ZxLocale.Numbers shape, digits;
    private final boolean hundredfold;

    private ShapedNumbers(
        ZxLocale.Numbers shape, ZxLocale.Numbers digits, boolean hundredfold) {
        this.shape = shape;
        this.digits = digits;
        this.hundredfold = hundredfold;
    }

    /** What MAKER makes, or two of them where the skeleton asks for both. */
    static ZxLocale.Numbers of(String text, Maker maker) {
        NumberSkeleton skeleton = new NumberSkeleton(text);
        if (skeleton.notation.isEmpty() || skeleton.style.isEmpty()) {
            return maker.make(text);
        }
        StringBuilder shape = new StringBuilder("precision-integer");
        StringBuilder digits = new StringBuilder("sign-never");
        for (String word : text.split(" ")) {
            boolean outside = word.startsWith("currency/") || word.startsWith("unit/")
                || word.startsWith("percent") || word.startsWith("unit-width-")
                || word.startsWith("sign-");
            if (!word.equals("scale/100")) {
                (outside ? shape : digits).append(' ').append(word);
            }
        }
        return new ShapedNumbers(maker.make(shape.toString()),
            maker.make(digits.toString()), skeleton.hundredfold);
    }

    @Override
    public LocaleText format(Object value) {
        double number = Double.parseDouble(value.toString());
        if (Double.isNaN(number) || Double.isInfinite(number)) {
            return shape.format(value);
        }
        double size = Math.abs(number);
        double sample = size == 0 || size == 1 ? size : 5;
        LocaleText around = shape.format(Math.copySign(sample, number));
        BigDecimal exact = new BigDecimal(value.toString()).abs();
        LocaleText inside =
            digits.format((hundredfold ? exact.movePointRight(2) : exact).toString());
        int[] outer = around.units(), inner = inside.units();
        int from = 0;
        while (from < outer.length && outer[from] != 1) {
            from++;
        }
        int to = from;
        while (to < outer.length && outer[to] == 1) {
            to++;
        }
        int[] units = new int[outer.length - (to - from) + inner.length];
        System.arraycopy(outer, 0, units, 0, from);
        System.arraycopy(inner, 0, units, from, inner.length);
        System.arraycopy(outer, to, units, from + inner.length, outer.length - to);
        return LocaleText.of(
            around.text.substring(0, from) + inside.text + around.text.substring(to),
            units);
    }
}
