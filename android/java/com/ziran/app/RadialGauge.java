package com.ziran.app;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;

/** Reuse the gauge's Android paints and geometry between display frames. */
final class RadialGauge {
    private static Paint stroke(float width) {
        Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(width);
        return paint;
    }

    private final Paint face = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint band = stroke(10), arc = stroke(10), rim = stroke(1);
    private final Paint completed = stroke(3), pending = stroke(3);
    private final Paint counter = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int lastInk, lastValue = -1;
    private boolean hasInk;
    private String text;
    private float baseline, lastSize = -1, lastRadius = -1;
    private float[] directions = new float[0], lines = new float[0];

    RadialGauge() {
        counter.setTextAlign(Paint.Align.CENTER);
        counter.setTypeface(Typeface.DEFAULT_BOLD);
    }

    private void setInk(int ink) {
        if (hasInk && lastInk == ink)
            return;
        hasInk = true;
        lastInk = ink;
        int rgb = ink & 0xffffff;
        band.setColor(rgb | (30 << 24));
        arc.setColor(rgb | (72 << 24));
        rim.setColor(rgb | (175 << 24));
        completed.setColor(rgb | (235 << 24));
        pending.setColor(rgb | (96 << 24));
    }

    private void updateMarks(int ticks, float radius) {
        if (directions.length != ticks * 2) {
            directions = new float[ticks * 2];
            lines = new float[ticks * 4];
            for (int i = 0; i < ticks; ++i) {
                double angle = 2 * Math.PI * i / ticks;
                directions[i * 2] = (float) Math.sin(angle);
                directions[i * 2 + 1] = (float) -Math.cos(angle);
            }
            completed.setStrokeWidth(ticks <= 40 ? 3 : 2);
            pending.setStrokeWidth(ticks <= 40 ? 3 : 2);
        } else if (lastRadius == radius) {
            return;
        }
        lastRadius = radius;
        float inner = radius - 15, outer = radius - 5;
        for (int i = 0; i < ticks; ++i) {
            float u = directions[2 * i], v = directions[2 * i + 1];
            lines[4 * i] = inner * u;
            lines[4 * i + 1] = inner * v;
            lines[4 * i + 2] = outer * u;
            lines[4 * i + 3] = outer * v;
        }
    }

    void draw(Canvas canvas, int x, int y, int w, int h, float radius, float progress,
        int ticks, int faceColor, int ink, int value, float textSize, int textColor,
        boolean counterOnly) {
        canvas.save();
        canvas.translate(x + w * .5f, y + h * .5f);
        canvas.scale(w / 300f, h / 300f);
        if (!counterOnly)
            drawDial(canvas, radius, progress, ticks, faceColor, ink);
        if (value >= 0)
            drawCounter(canvas, value, textSize, textColor);
        canvas.restore();
    }

    private void drawDial(Canvas canvas, float radius, float progress, int ticks,
        int faceColor, int ink) {
        setInk(ink);
        updateMarks(ticks, radius);
        if (face.getColor() != faceColor)
            face.setColor(faceColor);
        canvas.drawCircle(0, 0, radius, face);
        float mid = radius - 10;
        canvas.drawCircle(0, 0, mid, band);
        canvas.drawArc(-mid, -mid, mid, mid, -90, progress * 360, false, arc);
        canvas.drawCircle(0, 0, radius - 15, rim);
        canvas.drawCircle(0, 0, radius - 5, rim);
        int split = 4 * Math.min(ticks, 1 + (int) ((progress + .0001f) * ticks));
        if (split > 0)
            canvas.drawLines(lines, 0, split, completed);
        if (split < lines.length)
            canvas.drawLines(lines, split, lines.length - split, pending);
    }

    private void drawCounter(Canvas canvas, int value, float textSize, int textColor) {
        if (value != lastValue) {
            text = Integer.toString(value);
            lastValue = value;
        }
        float size = Math.min(textSize, 189f / text.length());
        if (size != lastSize) {
            counter.setTextSize(size);
            baseline = -(counter.ascent() + counter.descent()) * .5f;
            lastSize = size;
        }
        if (counter.getColor() != textColor)
            counter.setColor(textColor);
        canvas.drawText(text, 0, baseline, counter);
    }
}
