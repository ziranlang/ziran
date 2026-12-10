package com.ziran.app;

import android.graphics.Canvas;

/** Records scene primitives into the Android view's hardware display list. */
final class SceneFrame {
    interface Renderer {
        void draw(Canvas canvas, boolean fresh);
    }

    void begin(Canvas drawing, int x, int y, int width, int height, int background,
        boolean full) {
        drawing.drawColor(0xff000000 | background);
    }

    void draw(Canvas target, int width, int height, float density, Renderer renderer) {
        if (width <= 0 || height <= 0)
            return;
        int saved = target.save();
        target.scale(density, density);
        try {
            // Each invalidation records a complete display list. Android retains
            // it between frames; no CPU bitmap rasterization or upload is needed.
            renderer.draw(target, true);
        } finally {
            target.restoreToCount(saved);
        }
    }

    void close() {
    }
}
