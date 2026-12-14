package com.ziran.app;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Picture;
import android.graphics.RenderNode;
import android.os.Build;

/** Records scene primitives into the Android view's hardware display list. */
final class SceneFrame {
    interface Renderer {
        void draw(Canvas canvas, int part, int padding);
    }

    // nativeLayers supplies a generation for live images, plus y, viewport
    // edges, x, paged axis and modal state for a retained pan.
    final int[] metadata = new int[9];
    private LiveLayers live;
    private Layers layers;

    void draw(Canvas target, int width, int height, float density, Renderer renderer,
        int mode) {
        if (width <= 0 || height <= 0)
            return;
        int saved = target.save();
        target.scale(density, density);
        try {
            if (mode == 2) {
                if (live == null) {
                    close();
                    live = new LiveLayers();
                }
                live.draw(target, (int) Math.ceil(width / density),
                    (int) Math.ceil(height / density), renderer, metadata[0]);
            } else if (mode == 1) {
                int[] pan = metadata;
                if (layers == null
                    || !layers.matches(width, height, density, pan[8] != 0)) {
                    close();
                    layers = new Layers(width, height, density, pan[8] != 0);
                }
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

    private interface Layer {
        Canvas begin(int width, int height);
        void end();
        boolean ready();
        void draw(Canvas target);
        void close();
    }

    // Keep RenderNode references in a separate class for Android 9.
    private static final class NodeLayer implements Layer {
        private final RenderNode node;
        NodeLayer(String name) {
            node = new RenderNode(name);
        }
        public Canvas begin(int width, int height) {
            node.setPosition(0, 0, width, height);
            return node.beginRecording();
        }
        public void end() {
            node.endRecording();
        }
        public boolean ready() {
            return node.hasDisplayList();
        }
        public void draw(Canvas target) {
            target.drawRenderNode(node);
        }
        public void close() {
            node.discardDisplayList();
        }
    }

    // API 28 supports accelerated Picture playback. Record the original drawing
    // commands so panning does not traverse the scene through JNI every frame.
    private static final class PictureLayer implements Layer {
        private Picture picture;
        public Canvas begin(int width, int height) {
            picture = new Picture();
            return picture.beginRecording(width, height);
        }
        public void end() {
            picture.endRecording();
        }
        public boolean ready() {
            return picture != null;
        }
        public void draw(Canvas target) {
            target.drawPicture(picture);
        }
        public void close() {
            picture = null;
        }
    }

    // The entire page, scrim and dialog shadow behind a modal list stay fixed.
    // Rasterize that stack once at device resolution instead of compositing all
    // of it on every swipe frame. The bitmap belongs only to this pan generation.
    private static final class BackdropLayer implements Layer {
        private final int width, height;
        private final float density;
        private Picture picture;
        private Bitmap bitmap;

        BackdropLayer(int width, int height, float density) {
            this.width = width;
            this.height = height;
            this.density = density;
        }
        public Canvas begin(int w, int h) {
            picture = new Picture();
            Canvas canvas = picture.beginRecording(width, height);
            canvas.scale(density, density);
            return canvas;
        }
        public void end() {
            picture.endRecording();
            bitmap =
                Bitmap.createBitmap(picture, width, height, Bitmap.Config.HARDWARE);
            picture = null;
            bitmap.setDensity(Bitmap.DENSITY_NONE);
        }
        public boolean ready() {
            return bitmap != null;
        }
        public void draw(Canvas target) {
            int save = target.save();
            target.scale(1 / density, 1 / density);
            target.drawBitmap(bitmap, 0, 0, null);
            target.restoreToCount(save);
        }
        public void close() {
            bitmap = null;
        }
    }

    private static Layer newLayer(String name) {
        return Build.VERSION.SDK_INT >= 29 ? new NodeLayer(name) : new PictureLayer();
    }

    // Live images keep their original position in paint order. Record the
    // surrounding controls only once per layout, without caching pixel data.
    private static final class LiveLayers {
        private final Layer before = newLayer("ZX before live images");
        private final Layer after = newLayer("ZX after live images");
        private int generation, width, height;

        private void record(Layer layer, Renderer renderer, int part) {
            Canvas canvas = layer.begin(width, height);
            try {
                renderer.draw(canvas, part, 0);
            } finally {
                layer.end();
            }
        }

        void draw(Canvas target, int w, int h, Renderer renderer, int revision) {
            if (generation != revision || width != w || height != h || !before.ready()
                || !after.ready()) {
                generation = revision;
                width = w;
                height = h;
                record(before, renderer, 4);
                record(after, renderer, 6);
            }
            before.draw(target);
            int saved = target.save();
            try {
                renderer.draw(target, 5, 0);
            } finally {
                target.restoreToCount(saved);
            }
            after.draw(target);
        }
    }

    private static final class Layers {
        private static final int PADDING = 192;
        private final Layer before;
        private final int pixelsWide, pixelsHigh;
        private final float density;
        private final boolean modal;
        private final Layer rows = newLayer("ZX scrolling content");
        private final Layer after = newLayer("ZX after scroll");
        private int generation, origin, width, height;

        Layers(int w, int h, float scale, boolean dialog) {
            pixelsWide = w;
            pixelsHigh = h;
            density = scale;
            modal = dialog;
            // Bound the single extra RGBA surface to 12 MiB on phone displays.
            before = modal && w <= 4096 && h <= 4096 && w * h <= 3 * 1024 * 1024
                ? new BackdropLayer(w, h, scale)
                : newLayer("ZX before scroll");
        }

        boolean matches(int w, int h, float scale, boolean dialog) {
            return pixelsWide == w && pixelsHigh == h && density == scale
                && modal == dialog;
        }

        private void record(Layer layer, int part, int padding, Renderer renderer,
            boolean horizontal, int x) {
            Canvas canvas = layer.begin(width + (horizontal ? 2 * padding : 0),
                height + (horizontal ? 0 : 2 * padding));
            try {
                canvas.translate(
                    horizontal ? padding + x : 0, horizontal ? 0 : padding);
                renderer.draw(canvas, part, padding);
            } finally {
                layer.end();
            }
        }

        void draw(Canvas target, int w, int h, Renderer renderer, int[] pan) {
            boolean changed = width != w || height != h || generation != pan[0];
            if (changed || !before.ready() || !after.ready()) {
                width = w;
                height = h;
                generation = pan[0];
                record(before, 1, 0, renderer, false, 0);
                record(after, 3, 0, renderer, false, 0);
            }
            // A pager is bounded to one neighbour in either direction. Record
            // the entire strip once, even if the first move was a large one.
            boolean horizontal = pan[7] != 0;
            if (changed || !rows.ready()
                || (!horizontal && Math.abs(pan[1] - origin) > PADDING)) {
                origin = pan[1];
                record(rows, 2, horizontal ? width : PADDING, renderer, horizontal,
                    pan[6]);
            }
            before.draw(target);
            int save = target.save();
            target.clipRect(pan[2], pan[3], pan[4], pan[5]);
            target.translate(horizontal ? -width - pan[6] : 0,
                horizontal ? 0 : origin - pan[1] - PADDING);
            rows.draw(target);
            target.restoreToCount(save);
            after.draw(target);
        }

        void close() {
            before.close();
            rows.close();
            after.close();
        }
    }

    void close() {
        if (live != null) {
            live.before.close();
            live.after.close();
            live = null;
        }
        if (layers != null) {
            layers.close();
            layers = null;
        }
    }
}
