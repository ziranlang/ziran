package com.ziran.app;

import android.graphics.Canvas;
import android.graphics.RenderNode;

/** Records scene primitives into the Android view's hardware display list. */
final class SceneFrame {
    interface Renderer {
        void draw(Canvas canvas, int part, int padding);
    }

    // Shared with nativePan: generation, content offset, and fixed viewport edges.
    final int[] pan = new int[6];
    private Layers layers;

    void draw(Canvas target, int width, int height, float density, Renderer renderer,
        boolean panning) {
        if (width <= 0 || height <= 0)
            return;
        int saved = target.save();
        target.scale(density, density);
        try {
            if (panning) {
                if (layers == null)
                    layers = new Layers();
                layers.draw(target, (int) Math.ceil(width / density),
                    (int) Math.ceil(height / density), renderer, pan);
            } else {
                close();
                renderer.draw(target, 0, 0);
            }
        } finally {
            target.restoreToCount(saved);
        }
    }

    // RenderNode is public from API 29. Keep its references inside this class.
    private static final class Layers {
        private static final int PADDING = 192;
        private final RenderNode before = new RenderNode("ZX before scroll");
        private final RenderNode rows = new RenderNode("ZX scrolling content");
        private final RenderNode after = new RenderNode("ZX after scroll");
        private int generation, origin, width, height;

        private void record(
            RenderNode layer, int part, int padding, Renderer renderer) {
            layer.setPosition(0, 0, width, height + 2 * padding);
            Canvas canvas = layer.beginRecording();
            try {
                canvas.translate(0, padding);
                renderer.draw(canvas, part, padding);
            } finally {
                layer.endRecording();
            }
        }

        void draw(Canvas target, int w, int h, Renderer renderer, int[] pan) {
            boolean changed = width != w || height != h || generation != pan[0];
            if (changed || !before.hasDisplayList() || !after.hasDisplayList()) {
                width = w;
                height = h;
                generation = pan[0];
                record(before, 1, 0, renderer);
                record(after, 3, 0, renderer);
            }
            if (changed || !rows.hasDisplayList()
                || Math.abs(pan[1] - origin) > PADDING) {
                origin = pan[1];
                record(rows, 2, PADDING, renderer);
            }
            target.drawRenderNode(before);
            int save = target.save();
            target.clipRect(pan[2], pan[3], pan[4], pan[5]);
            target.translate(0, origin - pan[1] - PADDING);
            target.drawRenderNode(rows);
            target.restoreToCount(save);
            target.drawRenderNode(after);
        }

        void close() {
            before.discardDisplayList();
            rows.discardDisplayList();
            after.discardDisplayList();
        }
    }

    void close() {
        if (layers != null) {
            layers.close();
            layers = null;
        }
    }
}
