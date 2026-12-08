package com.ziran.app;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.graphics.RectF;

/** Retained pixels with whole-primitive rasterization and a device-pixel copy. */
final class SceneFrame {
    interface Renderer {
        void draw(Canvas canvas, boolean fresh);
    }

    private Bitmap pixels, scratch;
    private Canvas retained, canvas;
    private final Matrix matrix = new Matrix();
    private final RectF logical = new RectF();
    private final Rect changed = new Rect();
    private float scale;
    private boolean updated;

    void begin(Canvas drawing, int x, int y, int width, int height, int background,
        boolean full) {
        // Rasterize whole primitives on scratch. Clipping curves while drawing
        // changes antialiasing at fractional densities and leaves resize seams.
        drawing.drawColor(0xff000000 | background);
        drawing.getMatrix(matrix);
        logical.set(x, y, x + width, y + height);
        matrix.mapRect(logical);
        changed.set(full ? 0 : Math.max(0, (int) Math.floor(logical.left)),
            full ? 0 : Math.max(0, (int) Math.floor(logical.top)),
            full ? pixels.getWidth()
                 : Math.min(pixels.getWidth(), (int) Math.ceil(logical.right)),
            full ? pixels.getHeight()
                 : Math.min(pixels.getHeight(), (int) Math.ceil(logical.bottom)));
        updated = true;
    }

    void draw(Canvas target, int width, int height, float density, Renderer renderer) {
        if (width <= 0 || height <= 0)
            return;
        boolean fresh = pixels == null || pixels.getWidth() != width
            || pixels.getHeight() != height || scale != density;
        if (fresh) {
            close();
            pixels = bitmap(width, height);
            scratch = bitmap(width, height);
            retained = new Canvas(pixels);
            canvas = new Canvas(scratch);
            scale = density;
        }
        updated = false;
        int saved = canvas.save();
        canvas.scale(scale, scale);
        try {
            renderer.draw(canvas, fresh);
        } finally {
            canvas.restoreToCount(saved);
        }
        if (updated && !changed.isEmpty())
            retained.drawBitmap(scratch, changed, changed, null);
        target.drawBitmap(pixels, 0, 0, null);
    }

    private static Bitmap bitmap(int width, int height) {
        Bitmap result = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        result.setDensity(Bitmap.DENSITY_NONE);
        return result;
    }

    void close() {
        canvas = retained = null;
        if (pixels != null)
            pixels.recycle();
        if (scratch != null)
            scratch.recycle();
        pixels = scratch = null;
        updated = false;
    }
}
