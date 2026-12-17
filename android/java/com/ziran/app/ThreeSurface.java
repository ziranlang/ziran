package com.ziran.app;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.os.Build;
import android.os.Trace;
import java.nio.ByteBuffer;
import java.util.ArrayList;

/** Pixel decoding and Canvas presentation for the shared C GLES renderer. */
public final class ThreeSurface {
    // Hardware Canvas records references to mutable bitmaps. Do not overwrite
    // an earlier 3D draw while recording a second canvas in the same frame.
    private static final ArrayList<Bitmap> frames = new ArrayList<>();
    private static int used;
    private static Bitmap frame;

    static void beginFrame() {
        while (frames.size() > used)
            frames.remove(frames.size() - 1);
        used = 0;
    }

    public static Bitmap decode(byte[] bytes) {
        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(bytes, 0, bytes.length, bounds);
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0 || bounds.outWidth > 16384
            || bounds.outHeight > 16384
            || (long) bounds.outWidth * bounds.outHeight > 16777216)
            throw new IllegalArgumentException("invalid Three texture dimensions");
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inPreferredConfig = Bitmap.Config.ARGB_8888;
        options.inPremultiplied = false;
        options.inScaled = false;
        Bitmap image = BitmapFactory.decodeByteArray(bytes, 0, bytes.length, options);
        if (image == null)
            throw new IllegalArgumentException("cannot decode Three texture");
        if (image.getConfig() != Bitmap.Config.ARGB_8888) {
            Bitmap rgba = image.copy(Bitmap.Config.ARGB_8888, false);
            image.recycle();
            if (rgba == null) {
                throw new IllegalArgumentException(
                    "cannot convert Three texture to RGBA");
            }
            rgba.setPremultiplied(false);
            image = rgba;
        }
        return image;
    }

    private static void update(ByteBuffer pixels, int width, int height) {
        // Native can replay its last scene without another GL readback.
        if (pixels == null) {
            if (used == 0) {
                int last = frames.indexOf(frame);
                if (last < 0) {
                    frames.add(0, frame);
                } else if (last > 0) {
                    frames.set(last, frames.get(0));
                    frames.set(0, frame);
                }
                used++;
            }
            return;
        }
        if (used == frames.size())
            frames.add(null);
        frame = frames.get(used);
        if (frame == null || frame.getWidth() != width || frame.getHeight() != height) {
            frame = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
            frames.set(used, frame);
        }
        used++;
        frame.copyPixelsFromBuffer(pixels);
    }

    public static void draw(
        Canvas canvas, ByteBuffer pixels, int width, int height, int x, int y) {
        update(pixels, width, height);
        canvas.drawBitmap(frame, x, y, null);
    }

    public static void drawGl(
        Canvas canvas, ByteBuffer pixels, int width, int height, int x, int y) {
        boolean tracing = Build.VERSION.SDK_INT < 29 || Trace.isEnabled();
        if (tracing) {
            if (Build.VERSION.SDK_INT >= 29)
                Trace.setCounter("ZX Three pixels", (long) width * height);
            Trace.beginSection(
                pixels == null ? "ZX Three reuse" : "ZX Three bitmap copy");
        }
        try {
            update(pixels, width, height);
        } finally {
            if (tracing)
                Trace.endSection();
        }
        // OpenGL returns the bottom row first. Flip during composition so
        // animated poses do not require an extra full-frame memory copy.
        int saved = canvas.save();
        if (tracing)
            Trace.beginSection("ZX Three Canvas");
        try {
            canvas.translate(x, y + height);
            canvas.scale(1, -1);
            canvas.drawBitmap(frame, 0, 0, null);
        } finally {
            if (tracing)
                Trace.endSection();
            canvas.restoreToCount(saved);
        }
    }

    public static void close() {
        // A retained Android display list can outlive the activity draw.
        frames.clear();
        frame = null;
        used = 0;
    }
}
