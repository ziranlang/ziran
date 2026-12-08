package com.ziran.app;

import android.graphics.Bitmap;
import android.graphics.BlurMaskFilter;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Region;
import java.util.LinkedHashMap;
import java.util.Map;

/** Bounded access-ordered shadow cache, independent of retained frame pixels. */
final class Shadows implements AutoCloseable {
    private final LinkedHashMap<String, Bitmap> cache =
        new LinkedHashMap<>(16, .75f, true);
    private int bytes;
    void draw(Canvas target, int x, int y, int width, int height, int radius, int dx,
        int dy, int blur, int spread, int color) {
        if (width <= 0 || height <= 0 || (color >>> 24) == 0)
            return;
        int pad = 3 * ((blur + 1) / 2) + Math.abs(spread)
            + Math.max(Math.abs(dx), Math.abs(dy)) + 2;
        int w = width + 2 * pad, h = height + 2 * pad;
        long size = (long) w * h * 4;
        if (w > 16384 || h > 16384 || size > 8 * 1024 * 1024)
            throw new IllegalArgumentException("shadow exceeds 8 MiB");
        String key = width + ":" + height + ":" + radius + ":" + dx + ":" + dy + ":"
            + blur + ":" + spread + ":" + color;
        Bitmap bitmap = cache.get(key);
        if (bitmap == null) {
            while (bytes + size > 8 * 1024 * 1024 && !cache.isEmpty()) {
                Map.Entry<String, Bitmap> entry = cache.entrySet().iterator().next();
                bytes -= entry.getValue().getAllocationByteCount();
                entry.getValue().recycle();
                cache.remove(entry.getKey());
            }
            bitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
            bitmap.setDensity(Bitmap.DENSITY_NONE);
            Canvas canvas = new Canvas(bitmap);
            Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            paint.setColor(color);
            if (blur > 0)
                paint.setMaskFilter(
                    new BlurMaskFilter(blur / 2f, BlurMaskFilter.Blur.NORMAL));
            Path inside = new Path();
            inside.addRoundRect(new RectF(pad, pad, pad + width, pad + height), radius,
                radius, Path.Direction.CW);
            canvas.clipPath(inside, Region.Op.DIFFERENCE);
            float shapeRadius = Math.max(0, radius + spread);
            RectF shape = new RectF(pad - spread, pad - spread, pad + width + spread,
                pad + height + spread);
            shape.offset(dx, dy);
            canvas.drawRoundRect(shape, shapeRadius, shapeRadius, paint);
            cache.put(key, bitmap);
            bytes += bitmap.getAllocationByteCount();
        }
        target.drawBitmap(bitmap, x - pad, y - pad, null);
    }
    @Override
    public void close() {
        for (Bitmap bitmap : cache.values())
            bitmap.recycle();
        cache.clear();
        bytes = 0;
    }
}
