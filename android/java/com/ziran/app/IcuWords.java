package com.ziran.app;

import android.icu.text.BreakIterator;
import android.icu.text.Collator;
import android.icu.text.DateTimePatternGenerator;
import android.icu.text.DisplayContext;
import android.icu.text.ListFormatter;
import android.icu.text.LocaleDisplayNames;
import android.icu.text.Normalizer2;
import android.icu.text.NumberFormat;
import android.icu.text.RelativeDateTimeFormatter;
import android.icu.text.RuleBasedCollator;
import android.icu.util.Currency;
import android.icu.util.ULocale;
import android.os.Build;
import java.util.Arrays;

/**
 * Order, boundaries, names, lists and relative times of the LOCALE builtin over the
 *  system's ICU, from Android 7.
 */
final class IcuWords {
    private static final int ELEMENT = 18;
    private static String collatorKey;
    private static Collator collator;

    private IcuWords() {
    }

    static int compare(ULocale locale, String left, String right, int[] options) {
        String key = locale + Arrays.toString(options);
        if (!key.equals(collatorKey)) {
            Collator made = Collator.getInstance(locale);
            made.setDecomposition(Collator.CANONICAL_DECOMPOSITION);
            if (options[0] >= 0) {
                made.setStrength(options[0] == 3 ? Collator.PRIMARY : options[0]);
            }
            if (made instanceof RuleBasedCollator) {
                RuleBasedCollator rules = (RuleBasedCollator) made;
                if (options[0] == 3) {
                    rules.setCaseLevel(true);
                }
                if (options[1] >= 0) {
                    rules.setNumericCollation(options[1] == 1);
                }
                if (options[2] == 1) {
                    rules.setUpperCaseFirst(true);
                } else if (options[2] >= 0) {
                    rules.setLowerCaseFirst(options[2] == 2);
                }
                if (options[3] >= 0) {
                    rules.setAlternateHandlingShifted(options[3] == 1);
                }
            }
            collator = made;
            collatorKey = key;
        }
        return Integer.signum(collator.compare(left, right));
    }

    static double[] boundary(ULocale locale, int kind, String text, int index) {
        BreakIterator words = kind == 0 ? BreakIterator.getCharacterInstance(locale)
            : kind == 1                 ? BreakIterator.getWordInstance(locale)
                                        : BreakIterator.getSentenceInstance(locale);
        words.setText(text);
        int end = words.following(index);
        boolean word =
            kind == 1 && words.getRuleStatus() >= BreakIterator.WORD_NONE_LIMIT;
        return new double[] {words.previous(), end, word ? 1 : 0};
    }

    static String normalize(int form, String text) {
        return (form == 0   ? Normalizer2.getNFCInstance()
                : form == 1 ? Normalizer2.getNFDInstance()
                : form == 2 ? Normalizer2.getNFKCInstance()
                            : Normalizer2.getNFKDInstance())
            .normalize(text);
    }

    /** FIELD is that of a date, where CODE is of something else. */
    static String name(
        ULocale locale, int kind, String code, int field, int width, boolean standard) {
        if (kind == 5) {
            return DateTimePatternGenerator.getInstance(locale).getAppendItemName(
                field);
        }
        if (kind == 4) {
            return Currency.getInstance(code).getName(locale, Currency.LONG_NAME, null);
        }
        LocaleDisplayNames names = LocaleDisplayNames.getInstance(locale,
            standard ? DisplayContext.STANDARD_NAMES : DisplayContext.DIALECT_NAMES,
            width > 0 ? DisplayContext.LENGTH_SHORT : DisplayContext.LENGTH_FULL);
        if (kind == 0) {
            return names.regionDisplayName(code);
        }
        if (kind == 1) {
            return names.scriptDisplayName(code);
        }
        if (kind == 2) {
            return names.localeDisplayName(
                new ULocale.Builder().setLanguageTag(code).build());
        }
        String type = ULocale.toLegacyType("calendar", code);
        return names.keyValueDisplayName("calendar", type == null ? code : type);
    }

    static LocaleText list(ULocale locale, int kind, int width, String[] items) {
        ListFormatter format;
        if (Build.VERSION.SDK_INT >= 33) {
            format = ListFormatter.getInstance(locale,
                kind == 0       ? ListFormatter.Type.AND
                    : kind == 1 ? ListFormatter.Type.OR
                                : ListFormatter.Type.UNITS,
                width == 0       ? ListFormatter.Width.WIDE
                    : width == 1 ? ListFormatter.Width.SHORT
                                 : ListFormatter.Width.NARROW);
        } else if (Build.VERSION.SDK_INT >= 26 && kind == 0) {
            format = ListFormatter.getInstance(locale);
        } else {
            return EnglishText.list(kind, items);
        }
        String text = format.format((Object[]) items);
        int[] units = new int[text.length()];
        for (int i = 0, from = 0; i < items.length; i++) {
            int at = text.indexOf(items[i], from);
            for (int k = Math.max(at, 0); at >= 0 && k < at + items[i].length(); k++) {
                units[k] = ELEMENT;
            }
            from = at >= 0 ? at + items[i].length() : from;
        }
        return LocaleText.of(text, units);
    }

    private static final RelativeDateTimeFormatter.RelativeUnit[] UNITS = {
        RelativeDateTimeFormatter.RelativeUnit.YEARS,
        null,
        RelativeDateTimeFormatter.RelativeUnit.MONTHS,
        RelativeDateTimeFormatter.RelativeUnit.WEEKS,
        RelativeDateTimeFormatter.RelativeUnit.DAYS,
        RelativeDateTimeFormatter.RelativeUnit.HOURS,
        RelativeDateTimeFormatter.RelativeUnit.MINUTES,
        RelativeDateTimeFormatter.RelativeUnit.SECONDS,
    };

    static LocaleText relative(
        ULocale locale, int width, int unit, double amount, boolean words) {
        RelativeDateTimeFormatter format =
            RelativeDateTimeFormatter.getInstance(locale, null,
                width == 0       ? RelativeDateTimeFormatter.Style.LONG
                    : width == 1 ? RelativeDateTimeFormatter.Style.SHORT
                                 : RelativeDateTimeFormatter.Style.NARROW,
                DisplayContext.CAPITALIZATION_NONE);
        String text;
        if (Build.VERSION.SDK_INT >= 28) {
            RelativeDateTimeFormatter.RelativeDateTimeUnit[] all = {
                RelativeDateTimeFormatter.RelativeDateTimeUnit.YEAR,
                RelativeDateTimeFormatter.RelativeDateTimeUnit.QUARTER,
                RelativeDateTimeFormatter.RelativeDateTimeUnit.MONTH,
                RelativeDateTimeFormatter.RelativeDateTimeUnit.WEEK,
                RelativeDateTimeFormatter.RelativeDateTimeUnit.DAY,
                RelativeDateTimeFormatter.RelativeDateTimeUnit.HOUR,
                RelativeDateTimeFormatter.RelativeDateTimeUnit.MINUTE,
                RelativeDateTimeFormatter.RelativeDateTimeUnit.SECOND,
            };
            text = words ? format.format(amount, all[unit])
                         : format.formatNumeric(amount, all[unit]);
        } else if (UNITS[unit] != null) {
            // Android 7 and 8 know no words such as "tomorrow" by their distance.
            boolean past = amount < 0 || (amount == 0 && 1 / amount < 0);
            text = format.format(Math.abs(amount),
                past ? RelativeDateTimeFormatter.Direction.LAST
                     : RelativeDateTimeFormatter.Direction.NEXT,
                UNITS[unit]);
        } else {
            return EnglishText.relative(
                unit, amount, words, new IcuNumbers(ULocale.ENGLISH, ""));
        }
        LocaleText number =
            LocaleText.of(NumberFormat.getInstance(locale).formatToCharacterIterator(
                              Math.abs(amount)),
                IcuNumbers::field);
        int[] units = new int[text.length()], own = number.units();
        int at = text.indexOf(number.text);
        if (at >= 0) {
            System.arraycopy(own, 0, units, at, own.length);
        }
        return LocaleText.of(text, units);
    }
}
