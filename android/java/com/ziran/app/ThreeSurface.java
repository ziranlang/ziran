package com.ziran.app;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import java.nio.ByteBuffer;

/** Pixel decoding and Canvas presentation for the shared C GLES renderer. */
public final class ThreeSurface {
    private static Bitmap frame;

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

    public static void draw(
        Canvas canvas, ByteBuffer pixels, int width, int height, int x, int y) {
        if (frame == null || frame.getWidth() != width || frame.getHeight() != height) {
            close();
            frame = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        }
        frame.copyPixelsFromBuffer(pixels);
        canvas.drawBitmap(frame, x, y, null);
    }

    public static void close() {
        if (frame != null) {
            frame.recycle();
            frame = null;
        }
    }
}
