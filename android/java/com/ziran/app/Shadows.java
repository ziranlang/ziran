package com.ziran.app;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import java.util.LinkedHashMap;
import java.util.Map;

/** Bounded access-ordered shadow cache over the UI core's shared rasterizer. */
final class Shadows implements AutoCloseable {
    private final LinkedHashMap<String, Bitmap> cache =
        new LinkedHashMap<>(16, .75f, true);
    private int bytes;
    void draw(Canvas target, int x, int y, int width, int height, int radius, int dx,
        int dy, int blur, int spread, int color) {
        if (width <= 0 || height <= 0 || (color >>> 24) == 0)
            return;
        String key = width + ":" + height + ":" + radius + ":" + dx + ":" + dy + ":"
            + blur + ":" + spread + ":" + color;
        Bitmap bitmap = cache.get(key);
        if (bitmap == null) {
            int[] bounds = new int[3];
            int[] pixels = nativePixels(
                width, height, radius, dx, dy, blur, spread, color, bounds);
            if (pixels == null)
                throw new IllegalArgumentException("shadow exceeds 8 MiB");
            int w = bounds[0], h = bounds[1];
            long size = 4L * w * h;
            if (size > 8 * 1024 * 1024)
                throw new IllegalArgumentException("shadow exceeds 8 MiB");
            while (bytes + size > 8 * 1024 * 1024 && !cache.isEmpty()) {
                Map.Entry<String, Bitmap> entry = cache.entrySet().iterator().next();
                bytes -= entry.getValue().getAllocationByteCount();
                entry.getValue().recycle();
                cache.remove(entry.getKey());
            }
            bitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
            bitmap.setDensity(Bitmap.DENSITY_NONE);
            bitmap.setPixels(pixels, 0, w, 0, 0, w, h);
            cache.put(key, bitmap);
            bytes += bitmap.getAllocationByteCount();
        }
        int pad = (bitmap.getWidth() - width) / 2;
        target.drawBitmap(bitmap, x + dx - pad, y + dy - pad, null);
    }
    /* One mask per cache miss from the UI core: the blurred, spread rounded
     * rectangle with the element's own antialiased shape removed, tinted with
     * the shadow color. Bounds receives {width, height, pad}. */
    private static native int[] nativePixels(int width, int height, int radius, int dx,
        int dy, int blur, int spread, int color, int[] bounds);
    @Override
    public void close() {
        for (Bitmap bitmap : cache.values())
            bitmap.recycle();
        cache.clear();
        bytes = 0;
    }
}
