package com.ziran.app;

import java.text.AttributedCharacterIterator;
import java.text.BreakIterator;
import java.text.Collator;
import java.text.DateFormat;
import java.text.DecimalFormatSymbols;
import java.text.Normalizer;
import java.text.SimpleDateFormat;
import java.util.Currency;
import java.util.Date;
import java.util.GregorianCalendar;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.TimeZone;
import java.util.TreeSet;

/**
 * The LOCALE builtin over java.text, for Android 5 and 6, which have no ICU for apps.
 *  Their dates use the Gregorian calendar and the digits of the locale.
 */
final class JavaLocale implements ZxLocale.Data {
    /**
     * The skeletons that Android turns into patterns, which only its own class does.
     */
    interface Patterns {
        String best(Locale locale, String skeleton);
    }

    private static final Map<Object, Integer> FIELDS = new HashMap<>();
    static {
        FIELDS.put(DateFormat.Field.ERA, 19);
        FIELDS.put(DateFormat.Field.YEAR, 20);
        FIELDS.put(DateFormat.Field.MONTH, 21);
        FIELDS.put(DateFormat.Field.DAY_OF_MONTH, 22);
        FIELDS.put(DateFormat.Field.DAY_OF_WEEK, 23);
        FIELDS.put(DateFormat.Field.HOUR0, 24);
        FIELDS.put(DateFormat.Field.HOUR1, 24);
        FIELDS.put(DateFormat.Field.HOUR_OF_DAY0, 24);
        FIELDS.put(DateFormat.Field.HOUR_OF_DAY1, 24);
        FIELDS.put(DateFormat.Field.MINUTE, 25);
        FIELDS.put(DateFormat.Field.SECOND, 26);
        FIELDS.put(DateFormat.Field.MILLISECOND, 27);
        FIELDS.put(DateFormat.Field.AM_PM, 28);
        FIELDS.put(DateFormat.Field.TIME_ZONE, 29);
    }
    /** The fields that a skeleton holds, in its order. */
    private static final String ORDER = "GyMLEcdahHKkmsSz";
    /** The names of the fields of a date, by the numbers of a pattern generator. */
    private static final String[] NAMES = {"era", "year", "quarter", "month", "week",
        "week of month", "day of the week", "day of the year", "weekday of the month",
        "day", "AM/PM", "hour", "minute", "second", "fractional second", "time zone"};
    private final Patterns patterns;
    private Set<String> available;
    private String formatKey;
    private SimpleDateFormat format;

    JavaLocale(Patterns patterns) {
        this.patterns = patterns;
    }

    private static Locale locale(String tag) {
        return new Locale.Builder().setLanguageTag(tag).build();
    }

    @Override
    public String tag(
        String text, String language, String script, String region, String[] types) {
        Locale.Builder tag = new Locale.Builder().setLanguageTag(text);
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
        return tag.build().toLanguageTag();
    }

    @Override
    public String part(String tag, int part) {
        Locale locale = locale(tag);
        // toLanguageTag knows the new names of the languages that Java keeps by old
        // ones.
        String base = plain(locale);
        String text = part == 0 ? base
            : part == 1         ? base.split("-")[0]
            : part == 2         ? locale.getScript()
                                : locale.getCountry();
        return text.isEmpty() ? null : text;
    }

    @Override
    public String type(String tag, String key) {
        Locale locale = locale(tag);
        String type = key.equals("x") ? locale.getExtension('x')
                                      : locale.getUnicodeLocaleType(key);
        return type != null && type.isEmpty() ? "true" : type;
    }

    @Override
    public String likely(String tag, boolean add) {
        return tag;
    }

    @Override
    public String available(String tag) {
        if (available == null) {
            Set<String> tags = new HashSet<>();
            for (Locale known : DateFormat.getAvailableLocales()) {
                tags.add(known.toLanguageTag());
            }
            available = tags;
        }
        String at = plain(locale(tag));
        while (!available.contains(at)) {
            int end = at.lastIndexOf('-');
            if (end < 0) {
                return null;
            }
            at = at.substring(0, end);
        }
        return at;
    }

    @Override
    public String[] defaults(String tag) {
        Locale locale = tag == null ? Locale.getDefault() : locale(tag);
        char zero = DecimalFormatSymbols.getInstance(locale).getZeroDigit();
        String digits = zero == '\u0660' ? "arab"
            : zero == '\u06f0'           ? "arabext"
            : zero == '\u0966'           ? "deva"
            : zero == '\u09e6'           ? "beng"
            : zero == '\u1040'           ? "mymr"
                                         : "latn";
        return new String[] {locale.toLanguageTag(), digits, "gregory"};
    }

    @Override
    public String[] values(int kind) {
        Set<String> values = new TreeSet<>();
        if (kind == 0) {
            values.add("gregory");
        } else if (kind == 2) {
            for (Currency currency : Currency.getAvailableCurrencies()) {
                values.add(currency.getCurrencyCode());
            }
        } else if (kind == 3) {
            for (String name : TimeZone.getAvailableIDs()) {
                if (name.indexOf('/') > 0 && !name.startsWith("Etc/")
                    && !name.startsWith("SystemV/")) {
                    values.add(name);
                }
            }
        } else if (kind == 4) {
            values.add("latn");
        }
        return values.toArray(new String[0]);
    }

    @Override
    public String zone(String name) {
        if (name == null) {
            return TimeZone.getDefault().getID();
        }
        for (String known : TimeZone.getAvailableIDs()) {
            if (known.equalsIgnoreCase(name)) {
                return known;
            }
        }
        return null;
    }

    @Override
    public String pattern(String tag, String skeleton) {
        return patterns.best(locale(tag), skeleton);
    }

    @Override
    public String pattern(String tag, int date, int time) {
        Locale locale = locale(tag);
        DateFormat style = date < 0 ? DateFormat.getTimeInstance(time, locale)
            : time < 0              ? DateFormat.getDateInstance(date, locale)
                       : DateFormat.getDateTimeInstance(date, time, locale);
        return ((SimpleDateFormat) style).toPattern();
    }

    @Override
    public String skeleton(String pattern) {
        int[] counts = new int[ORDER.length()];
        boolean quoted = false;
        for (int i = 0; i < pattern.length(); i++) {
            char c = pattern.charAt(i);
            quoted ^= c == '\'';
            int at = quoted ? -1 : ORDER.indexOf(c);
            if (at >= 0) {
                counts[at]++;
            }
        }
        StringBuilder skeleton = new StringBuilder();
        for (int at = 0; at < counts.length; at++) {
            for (int i = 0; i < counts[at] && ORDER.charAt(at) != 'a'; i++) {
                skeleton.append(ORDER.charAt(at));
            }
        }
        return skeleton.toString();
    }

    @Override
    public LocaleText date(String tag, String pattern, String zone, double time) {
        String key = tag + '\n' + zone + '\n' + pattern;
        if (!key.equals(formatKey)) {
            Locale locale = locale(tag);
            SimpleDateFormat made = new SimpleDateFormat(pattern, locale);
            GregorianCalendar calendar =
                new GregorianCalendar(TimeZone.getTimeZone(zone), locale);
            calendar.setGregorianChange(new Date(Long.MIN_VALUE));
            made.setCalendar(calendar);
            format = made;
            formatKey = key;
        }
        return LocaleText.of(
            format.formatToCharacterIterator(new Date((long) time)), JavaLocale::field);
    }

    private static int field(AttributedCharacterIterator.Attribute field) {
        Integer number = FIELDS.get(field);
        return number == null ? 0 : number;
    }

    @Override
    public LocaleText dates(
        String tag, String skeleton, String zone, double start, double end) {
        String pattern = pattern(tag, skeleton);
        return LocaleText.range(
            date(tag, pattern, zone, start), date(tag, pattern, zone, end));
    }

    @Override
    public ZxLocale.Numbers numbers(String tag, String skeleton) {
        return ShapedNumbers.of(skeleton, text -> new JavaNumbers(locale(tag), text));
    }

    @Override
    public int currencyDigits(String code) {
        return Math.max(Currency.getInstance(code).getDefaultFractionDigits(), 0);
    }

    @Override
    public String plural(String tag, int kind, String skeleton, double value) {
        return JavaNumbers.plural(kind, value);
    }

    @Override
    public String[] plurals(String tag, int kind) {
        return kind == 0 ? new String[] {"one", "other"}
                         : new String[] {"few", "one", "two", "other"};
    }

    @Override
    public LocaleText list(String tag, int kind, int width, String[] items) {
        return EnglishText.list(kind, items);
    }

    @Override
    public LocaleText relative(
        String tag, int width, int unit, double amount, boolean words) {
        return EnglishText.relative(unit, amount, words, numbers("en", ""));
    }

    @Override
    public String name(
        String tag, int kind, String code, int field, int width, boolean standard) {
        Locale in = locale(tag);
        Locale.Builder named = new Locale.Builder();
        return kind == 0 ? named.setRegion(code).build().getDisplayCountry(in)
            : kind == 1  ? named.setScript(code).build().getDisplayScript(in)
            : kind == 2  ? locale(code).getDisplayName(in)
            : kind == 4  ? Currency.getInstance(code).getDisplayName(in)
            : kind == 5  ? NAMES[Math.min(field, NAMES.length - 1)]
                         : code;
    }

    @Override
    public int compare(String tag, String left, String right, int[] options) {
        Collator collator = Collator.getInstance(locale(tag));
        collator.setDecomposition(Collator.CANONICAL_DECOMPOSITION);
        // It compares neither digits as numbers nor one case before the other.
        if (options[0] >= 0) {
            collator.setStrength(options[0] == 3 ? Collator.PRIMARY : options[0]);
        }
        return Integer.signum(collator.compare(left, right));
    }

    @Override
    public double[] boundary(String tag, int kind, String text, int index) {
        Locale locale = locale(tag);
        BreakIterator words = kind == 0 ? BreakIterator.getCharacterInstance(locale)
            : kind == 1                 ? BreakIterator.getWordInstance(locale)
                                        : BreakIterator.getSentenceInstance(locale);
        words.setText(text);
        int end = words.following(index);
        int start = words.previous();
        boolean word = false;
        for (int i = start; kind == 1 && i < end; i++) {
            word |= Character.isLetterOrDigit(text.codePointAt(i));
        }
        return new double[] {start, end, word ? 1 : 0};
    }

    @Override
    public String normalize(int form, String text) {
        Normalizer.Form[] forms = {Normalizer.Form.NFC, Normalizer.Form.NFD,
            Normalizer.Form.NFKC, Normalizer.Form.NFKD};
        return Normalizer.normalize(text, forms[form]);
    }

    private static String plain(Locale locale) {
        return new Locale.Builder()
            .setLocale(locale)
            .clearExtensions()
            .build()
            .toLanguageTag();
    }
}
