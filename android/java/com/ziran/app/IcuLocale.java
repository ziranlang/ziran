package com.ziran.app;

import android.icu.text.DateFormat;
import android.icu.text.DateIntervalFormat;
import android.icu.text.DateTimePatternGenerator;
import android.icu.text.NumberingSystem;
import android.icu.text.PluralRules;
import android.icu.text.SimpleDateFormat;
import android.icu.util.Calendar;
import android.icu.util.Currency;
import android.icu.util.DateInterval;
import android.icu.util.GregorianCalendar;
import android.icu.util.TimeZone;
import android.icu.util.ULocale;
import android.os.Build;
import java.text.AttributedCharacterIterator;
import java.util.Date;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
import java.util.TreeSet;

/**
 * The LOCALE builtin over the system's ICU, from Android 7. An operand that ICU
 * rejects throws an IllegalArgumentException.
 */
final class IcuLocale implements ZxLocale.Data {
    private static final Map<Object, Integer> FIELDS = new HashMap<>();
    static {
        FIELDS.put(DateFormat.Field.ERA, 19);
        FIELDS.put(DateFormat.Field.YEAR, 20);
        FIELDS.put(DateFormat.Field.EXTENDED_YEAR, 20);
        FIELDS.put(DateFormat.Field.MONTH, 21);
        FIELDS.put(DateFormat.Field.DAY_OF_MONTH, 22);
        FIELDS.put(DateFormat.Field.DAY_OF_WEEK, 23);
        FIELDS.put(DateFormat.Field.DOW_LOCAL, 23);
        FIELDS.put(DateFormat.Field.HOUR0, 24);
        FIELDS.put(DateFormat.Field.HOUR1, 24);
        FIELDS.put(DateFormat.Field.HOUR_OF_DAY0, 24);
        FIELDS.put(DateFormat.Field.HOUR_OF_DAY1, 24);
        FIELDS.put(DateFormat.Field.MINUTE, 25);
        FIELDS.put(DateFormat.Field.SECOND, 26);
        FIELDS.put(DateFormat.Field.MILLISECOND, 27);
        FIELDS.put(DateFormat.Field.AM_PM, 28);
        if (Build.VERSION.SDK_INT >= 28) {
            FIELDS.put(DateFormat.Field.AM_PM_MIDNIGHT_NOON, 28);
            FIELDS.put(DateFormat.Field.FLEXIBLE_DAY_PERIOD, 28);
        }
        FIELDS.put(DateFormat.Field.TIME_ZONE, 29);
        // The related year and the cyclic name share the field of the year.
    }
    private Set<String> available;
    private String formatKey;
    private SimpleDateFormat format;

    private static ULocale locale(String tag) {
        return new ULocale.Builder().setLanguageTag(tag).build();
    }

    @Override
    public String tag(
        String text, String language, String script, String region, String[] types) {
        ULocale.Builder tag = new ULocale.Builder().setLanguageTag(text);
        if (language != null) {
            tag.setLanguage(language);
        }
        if (script != null) {
            tag.setScript(script);
        }
        if (region != null) {
            tag.setRegion(region);
        }
        for (int i = 0; i + 1 < types.length; i += 2) {
            tag.setUnicodeLocaleKeyword(types[i], types[i + 1]);
        }
        return ULocale.createCanonical(tag.build().getName()).toLanguageTag();
    }

    @Override
    public String part(String tag, int part) {
        ULocale locale = locale(tag);
        String text = part == 0 ? new ULocale(locale.getBaseName()).toLanguageTag()
            : part == 1         ? locale.getLanguage()
            : part == 2         ? locale.getScript()
                                : locale.getCountry();
        return !text.isEmpty() ? text : part == 1 ? "und" : null;
    }

    @Override
    public String type(String tag, String key) {
        ULocale locale = locale(tag);
        return key.equals("x") ? locale.getExtension('x')
                               : locale.getUnicodeLocaleType(key);
    }

    @Override
    public String likely(String tag, boolean add) {
        ULocale locale = locale(tag);
        return (
            add ? ULocale.addLikelySubtags(locale) : ULocale.minimizeSubtags(locale))
            .toLanguageTag();
    }

    @Override
    public String available(String tag) {
        if (available == null) {
            Set<String> names = new HashSet<>();
            for (ULocale known : ULocale.getAvailableLocales()) {
                names.add(known.getBaseName());
            }
            available = names;
        }
        for (ULocale at = new ULocale(locale(tag).getBaseName());
            at != null && !at.getBaseName().isEmpty(); at = at.getFallback()) {
            // A region can imply a script, as zh-TW does. Its data is under both.
            String name = at.getBaseName();
            if (available.contains(name)
                || (name.indexOf('_') >= 0
                    && available.contains(
                        ULocale.addLikelySubtags(at).getBaseName()))) {
                return at.toLanguageTag();
            }
        }
        return null;
    }

    @Override
    public String[] defaults(String tag) {
        ULocale locale = tag == null ? ULocale.getDefault() : locale(tag);
        return new String[] {locale.toLanguageTag(),
            NumberingSystem.getInstance(locale).getName(),
            ULocale.toUnicodeLocaleType("ca", Calendar.getInstance(locale).getType())};
    }

    @Override
    public String[] values(int kind) {
        Set<String> values = new TreeSet<>();
        if (kind == 0) {
            for (String type :
                Calendar.getKeywordValuesForLocale("calendar", ULocale.ROOT, false)) {
                values.add(ULocale.toUnicodeLocaleType("ca", type));
            }
        } else if (kind == 1) {
            for (String type :
                android.icu.text.Collator.getKeywordValues("collation")) {
                values.add(ULocale.toUnicodeLocaleType("co", type));
            }
            values.remove("standard");
            values.remove("search");
        } else if (kind == 2) {
            for (Currency currency : Currency.getAvailableCurrencies()) {
                values.add(currency.getCurrencyCode());
            }
        } else if (kind == 3 && Build.VERSION.SDK_INT < 28) {
            for (String zone : TimeZone.getAvailableIDs()) {
                if (zone.indexOf('/') > 0 && zone.equals(TimeZone.getCanonicalID(zone))
                    && !zone.startsWith("Etc/")) {
                    values.add(zone);
                }
            }
        } else if (kind == 3) {
            values.addAll(TimeZone.getAvailableIDs(
                TimeZone.SystemTimeZoneType.CANONICAL_LOCATION, null, null));
        } else {
            for (String name : NumberingSystem.getAvailableNames()) {
                if (!NumberingSystem.getInstanceByName(name).isAlgorithmic()) {
                    values.add(name);
                }
            }
        }
        values.remove(null);
        return values.toArray(new String[0]);
    }

    @Override
    public String zone(String name) {
        String zone = name == null ? java.util.TimeZone.getDefault().getID() : name;
        String canonical = TimeZone.getCanonicalID(zone);
        for (String known :
            canonical == null ? TimeZone.getAvailableIDs() : new String[0]) {
            if (known.equalsIgnoreCase(zone)) {
                return TimeZone.getCanonicalID(known);
            }
        }
        return canonical;
    }

    @Override
    public String pattern(String tag, String skeleton) {
        return DateTimePatternGenerator.getInstance(locale(tag))
            .getBestPattern(skeleton, DateTimePatternGenerator.MATCH_HOUR_FIELD_LENGTH);
    }

    @Override
    public String pattern(String tag, int date, int time) {
        ULocale locale = locale(tag);
        DateFormat style = date < 0 ? DateFormat.getTimeInstance(time, locale)
            : time < 0              ? DateFormat.getDateInstance(date, locale)
                       : DateFormat.getDateTimeInstance(date, time, locale);
        return ((SimpleDateFormat) style).toPattern();
    }

    @Override
    public String skeleton(String pattern) {
        return DateTimePatternGenerator.getEmptyInstance().getSkeleton(pattern);
    }

    private static TimeZone zoneOf(String name) {
        return TimeZone.getTimeZone(name);
    }

    @Override
    public LocaleText date(String tag, String pattern, String zone, double time) {
        String key = tag + '\n' + zone + '\n' + pattern;
        if (!key.equals(formatKey)) {
            SimpleDateFormat made = new SimpleDateFormat(pattern, locale(tag));
            Calendar calendar = made.getCalendar();
            if (calendar.getType().equals("gregorian")) {
                ((GregorianCalendar) calendar)
                    .setGregorianChange(new Date(Long.MIN_VALUE));
            }
            calendar.setTimeZone(zoneOf(zone));
            format = made;
            formatKey = key;
        }
        return LocaleText.of(
            format.formatToCharacterIterator(new Date((long) time)), IcuLocale::field);
    }

    private static int field(AttributedCharacterIterator.Attribute field) {
        Integer number = FIELDS.get(field);
        return number == null ? 0 : number;
    }

    @Override
    public LocaleText dates(
        String tag, String skeleton, String zone, double start, double end) {
        DateIntervalFormat format =
            DateIntervalFormat.getInstance(skeleton, locale(tag));
        format.setTimeZone(zoneOf(zone));
        String text = format.format(new DateInterval((long) start, (long) end));
        String one = format.format(new DateInterval((long) start, (long) start));
        return LocaleText.sides(text, !text.equals(one));
    }

    @Override
    public ZxLocale.Numbers numbers(String tag, String skeleton) {
        return ShapedNumbers.of(skeleton, text -> new IcuNumbers(locale(tag), text));
    }

    @Override
    public int currencyDigits(String code) {
        return Currency.getInstance(code).getDefaultFractionDigits();
    }

    private static PluralRules rules(String tag, int kind) {
        return PluralRules.forLocale(locale(tag),
            kind == 1 ? PluralRules.PluralType.ORDINAL
                      : PluralRules.PluralType.CARDINAL);
    }

    /** Android shows no way to count zeros after the separator, as in "1.0". */
    @Override
    public String plural(String tag, int kind, String skeleton, double value) {
        return rules(tag, kind).select(IcuNumbers.rounded(skeleton, value));
    }

    @Override
    public String[] plurals(String tag, int kind) {
        return rules(tag, kind).getKeywords().toArray(new String[0]);
    }

    @Override
    public LocaleText list(String tag, int kind, int width, String[] items) {
        return IcuWords.list(locale(tag), kind, width, items);
    }

    @Override
    public LocaleText relative(
        String tag, int width, int unit, double amount, boolean words) {
        return IcuWords.relative(locale(tag), width, unit, amount, words);
    }

    @Override
    public String name(
        String tag, int kind, String code, int field, int width, boolean standard) {
        return IcuWords.name(locale(tag), kind, code, field, width, standard);
    }

    @Override
    public int compare(String tag, String left, String right, int[] options) {
        return IcuWords.compare(locale(tag), left, right, options);
    }

    @Override
    public double[] boundary(String tag, int kind, String text, int index) {
        return IcuWords.boundary(locale(tag), kind, text, index);
    }

    @Override
    public String normalize(int form, String text) {
        return IcuWords.normalize(form, text);
    }
}
