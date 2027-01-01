package com.ziran.app;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.Build;
import android.text.Layout;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.StaticLayout;
import android.text.TextPaint;
import android.text.TextUtils;
import android.text.style.LineHeightSpan;
import android.text.style.MetricAffectingSpan;
import android.text.style.ReplacementSpan;

/** Breaks a text as React Native's TextLayoutManager has Android break it. */
final class Paragraph {
    private static final int SIMPLE = 1, BALANCED = 2, HYPHENS = 4, ALL_HYPHENS = 8,
                             BARE = 16, HEAD = 32, MIDDLE = 64, TAIL = 128;
    /** Ints that a line takes in the answer. */
    private static final int LINE = 8;

    private Paragraph() {
    }

    private static void write(Fonts fonts, TextPaint paint, float size, int weight,
        int italic, float spacing) {
        paint.setTextSize(size);
        paint.setLetterSpacing(size > 0 ? spacing / size : 0);
        fonts.apply(paint, weight, italic);
    }

    private static final class Style extends MetricAffectingSpan {
        private final Fonts fonts;
        private final float size, spacing;
        private final int weight, italic;
        Style(Fonts fonts, float size, int weight, int italic, float spacing) {
            this.fonts = fonts;
            this.size = size;
            this.weight = weight;
            this.italic = italic;
            this.spacing = spacing;
        }
        @Override
        public void updateMeasureState(TextPaint paint) {
            write(fonts, paint, size, weight, italic, spacing);
        }
        @Override
        public void updateDrawState(TextPaint paint) {
            updateMeasureState(paint);
        }
    }

    private static final class Box extends ReplacementSpan {
        private final int width, height;
        Box(int width, int height) {
            this.width = width;
            this.height = height;
        }
        @Override
        public int getSize(Paint paint, CharSequence text, int start, int end,
            Paint.FontMetricsInt metrics) {
            if (metrics != null) {
                metrics.ascent = metrics.top = -height;
                metrics.descent = metrics.bottom = 0;
            }
            return width;
        }
        @Override
        public void draw(Canvas canvas, CharSequence text, int start, int end, float x,
            int top, int y, int bottom, Paint paint) {
        }
    }

    /** Spreads the height of a line as React Native's CustomLineHeightSpan does. */
    private static final class Height implements LineHeightSpan {
        private final int height, length;
        Height(float height, int length) {
            this.height = (int) Math.ceil(height - .001f);
            this.length = length;
        }
        @Override
        public void chooseHeight(CharSequence text, int start, int end, int first,
            int down, Paint.FontMetricsInt metrics) {
            float spare = height - (metrics.descent - metrics.ascent);
            metrics.ascent -= (int) Math.ceil(spare / 2);
            metrics.descent += (int) Math.floor(spare / 2);
            if (start == 0)
                metrics.top = metrics.ascent;
            if (end == length)
                metrics.bottom = metrics.descent;
        }
    }

    /**
     * RUNS has the end, weight, italic and box of each run, and SIZES its size and
     * spacing, all in pixels. MOST is how many lines show, or 0 for all. Every line
     * answers with its end, ascent, descent, what the font wants beyond them, whether
     * it ends inside a word, and the part of the text that an ellipsis replaces.
     */
    static int[] lines(Fonts fonts, String text, int width, int how, int[] runs,
        float[] sizes, float height, int most) {
        if (Build.VERSION.SDK_INT < 23)
            return new int[0];
        TextPaint paint = new TextPaint(Paint.ANTI_ALIAS_FLAG);
        write(fonts, paint, sizes[0], runs[1], runs[2], sizes[1]);
        CharSequence styled = text;
        if (runs.length > 4 || runs[3] != 0 || height > 0) {
            SpannableString spans = new SpannableString(text);
            if (height > 0)
                spans.setSpan(new Height(height, text.length()), 0, text.length(),
                    Spanned.SPAN_INCLUSIVE_INCLUSIVE);
            for (int i = 0, start = 0; i * 4 < runs.length; i++) {
                int end = runs[i * 4], box = runs[i * 4 + 3];
                if (end > start)
                    spans.setSpan(box != 0
                            ? new Box(Math.max(box, 0), Math.round(sizes[i * 2]))
                            : new Style(fonts, sizes[i * 2], runs[i * 4 + 1],
                                  runs[i * 4 + 2], sizes[i * 2 + 1]),
                        start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
                start = end;
            }
            styled = spans;
        }
        StaticLayout.Builder builder =
            StaticLayout.Builder.obtain(styled, 0, text.length(), paint, width)
                .setLineSpacing(0, 1)
                .setIncludePad((how & BARE) == 0)
                .setBreakStrategy((how & SIMPLE) != 0 ? Layout.BREAK_STRATEGY_SIMPLE
                        : (how & BALANCED) != 0       ? Layout.BREAK_STRATEGY_BALANCED
                                                : Layout.BREAK_STRATEGY_HIGH_QUALITY)
                .setHyphenationFrequency((how & ALL_HYPHENS) != 0
                        ? Layout.HYPHENATION_FREQUENCY_FULL
                        : (how & HYPHENS) != 0 ? Layout.HYPHENATION_FREQUENCY_NORMAL
                                               : Layout.HYPHENATION_FREQUENCY_NONE);
        if (Build.VERSION.SDK_INT >= 28)
            builder.setUseLineSpacingFromFallbacks(true);
        if (most > 0)
            builder.setMaxLines(most).setEllipsize((how & HEAD) != 0
                    ? TextUtils.TruncateAt.START
                    : (how & MIDDLE) != 0 ? TextUtils.TruncateAt.MIDDLE
                    : (how & TAIL) != 0   ? TextUtils.TruncateAt.END
                                          : null);
        StaticLayout layout = builder.build();
        int count = layout.getLineCount();
        int[] lines = new int[count * LINE];
        for (int i = 0; i < count; i++) {
            int base = layout.getLineBaseline(i), end = layout.getLineEnd(i);
            int top = i == 0 ? -layout.getTopPadding() : 0;
            int bottom = i == count - 1 ? layout.getBottomPadding() : 0;
            int at = i * LINE;
            lines[at] = end;
            lines[at + 1] = base - layout.getLineTop(i) - top;
            lines[at + 2] = layout.getLineBottom(i) - base - bottom;
            lines[at + 3] = top;
            lines[at + 4] = bottom;
            int cut = layout.getEllipsisCount(i);
            lines[at + 5] = cut == 0 && broken(layout, styled, paint, i, end) ? 1 : 0;
            lines[at + 6] =
                cut == 0 ? 0 : layout.getLineStart(i) + layout.getEllipsisStart(i);
            lines[at + 7] = cut == 0 ? 0 : lines[at + 6] + cut;
        }
        return lines;
    }

    /** Whether Android adds a hyphen at the end of LINE, which makes it wider. */
    private static boolean broken(
        Layout layout, CharSequence text, TextPaint paint, int line, int end) {
        if (end == 0 || end >= text.length() || !Character.isLetter(text.charAt(end))
            || !Character.isLetter(text.charAt(end - 1))
                && text.charAt(end - 1) != '\u00ad')
            return false;
        float letters =
            Layout.getDesiredWidth(text, layout.getLineStart(line), end, paint);
        return layout.getLineMax(line) > letters + .5f;
    }
}
