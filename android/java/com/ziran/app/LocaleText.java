package com.ziran.app;

import java.text.AttributedCharacterIterator;
import java.util.Map;

/**
 * Formatted text as the LOCALE builtin gives it: the text, then its end, field and
 * side of a range for each part.
 */
final class LocaleText {
    final String text;
    final int[] runs;

    private LocaleText(String text, int[] runs) {
        this.text = text;
        this.runs = runs;
    }

    /** What a field of a formatter is called in ZX, or 0 for text in between. */
    interface Fields {
        int number(AttributedCharacterIterator.Attribute field);
    }

    static LocaleText of(AttributedCharacterIterator parts, Fields fields) {
        StringBuilder text = new StringBuilder();
        for (char c = parts.first(); c != AttributedCharacterIterator.DONE;
            c = parts.next()) {
            text.append(c);
        }
        int[] units = new int[text.length()];
        for (int at = 0; at < units.length;) {
            parts.setIndex(parts.getBeginIndex() + at);
            int end = parts.getRunLimit() - parts.getBeginIndex();
            int field = 0;
            for (Map.Entry<AttributedCharacterIterator.Attribute, Object> entry :
                parts.getAttributes().entrySet()) {
                field = Math.max(field, fields.number(entry.getKey()));
            }
            for (; at < end; at++) {
                units[at] = field;
            }
        }
        return of(text.toString(), units);
    }

    /** Both texts with a dash between them, or one where they are the same. */
    static LocaleText range(LocaleText start, LocaleText end) {
        if (start.text.equals(end.text)) {
            return start;
        }
        String dash = " – ";
        int from = start.text.length() + dash.length(), run = start.runs.length;
        int[] runs = new int[run + 3 + end.runs.length];
        for (int i = 0; i < run; i += 3) {
            runs[i] = start.runs[i];
            runs[i + 1] = start.runs[i + 1];
            runs[i + 2] = 1;
        }
        runs[run] = from;
        for (int i = 0; i < end.runs.length; i += 3) {
            runs[run + 3 + i] = from + end.runs[i];
            runs[run + 4 + i] = end.runs[i + 1];
            runs[run + 5 + i] = 2;
        }
        return new LocaleText(start.text + dash + end.text, runs);
    }

    /**
     * A range of which only the text is known. The dash tells its sides, and one of the
     * same start and end has none.
     */
    static LocaleText sides(String text, boolean two) {
        int from = 0;
        while (two && from < text.length() && "–—～~-".indexOf(text.charAt(from)) < 0) {
            from++;
        }
        int to = from + 1;
        if (!two || to >= text.length()) {
            return new LocaleText(text, new int[] {text.length(), 0, two ? 1 : 0});
        }
        while (from > 0 && Character.isSpaceChar(text.charAt(from - 1))) {
            from--;
        }
        while (to < text.length() && Character.isSpaceChar(text.charAt(to))) {
            to++;
        }
        return new LocaleText(
            text, new int[] {from, 0, 1, to, 0, 0, text.length(), 0, 2});
    }

    /** The field of each unit of the text. */
    int[] units() {
        int[] units = new int[text.length()];
        for (int run = 0, at = 0; run < runs.length; run += 3) {
            for (; at < runs[run]; at++) {
                units[at] = runs[run + 1];
            }
        }
        return units;
    }

    static LocaleText of(String text, int[] units) {
        int count = 0;
        for (int i = 0; i < units.length; i++) {
            count += i + 1 == units.length || units[i] != units[i + 1] ? 1 : 0;
        }
        int[] runs = new int[count * 3];
        for (int i = 0, run = 0; i < units.length; i++) {
            if (i + 1 == units.length || units[i] != units[i + 1]) {
                runs[run] = i + 1;
                runs[run + 1] = units[i];
                run += 3;
            }
        }
        return new LocaleText(text, runs);
    }
}
