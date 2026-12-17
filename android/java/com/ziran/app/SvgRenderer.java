package com.ziran.app;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import java.util.Arrays;

/** The optional UI host's vector painter; no compiler or application state. */
final class SvgRenderer {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF oval = new RectF();
    private final Path scratch = new Path();
    private final float[][] geometryKeys = new float[16][];
    private final Path[] icons = new Path[geometryKeys.length];
    private final int[] offsets = new int[geometryKeys.length];
    private int next;

    // The native painter reuses immutable coordinate arrays for small icons.
    // An offset selects one path within a compound icon. Tint and placement
    // are still supplied independently for each draw.
    private Path path(
        float[] geometry, int offset, int count, boolean ellipse, boolean closed) {
        Path path = scratch;
        if (geometry.length <= 320) {
            for (int i = 0; i < geometryKeys.length; i++) {
                if (offsets[i] == offset && Arrays.equals(geometryKeys[i], geometry))
                    return icons[i];
            }
            if (icons[next] == null)
                icons[next] = new Path();
            geometryKeys[next] = geometry;
            offsets[next] = offset;
            path = icons[next];
            next = (next + 1) % icons.length;
        }
        path.rewind();
        if (ellipse) {
            float cx = geometry[offset], cy = geometry[offset + 1],
                  rx = geometry[offset + 3], ry = geometry[offset + 4];
            oval.set(cx - rx, cy - ry, cx + rx, cy + ry);
            path.addOval(oval, Path.Direction.CW);
        } else {
            path.moveTo(geometry[offset], geometry[offset + 1]);
            for (int p = 1; p < count; p++) {
                int at = offset + p * 3;
                if (geometry[at + 2] != 0)
                    path.moveTo(geometry[at], geometry[at + 1]);
                else
                    path.lineTo(geometry[at], geometry[at + 1]);
            }
            if (closed)
                path.close();
        }
        return path;
    }

    void draw(Canvas canvas, float[] geometry, int[] styles, int x, int y, int width,
        int height) {
        int saved = canvas.save();
        canvas.translate(x, y);
        canvas.clipRect(0, 0, width, height);
        int offset = 0;
        for (int i = 0; i < styles.length; i += 4) {
            int count = (int) geometry[offset++];
            boolean ellipse = geometry[offset++] != 0, closed = geometry[offset++] != 0;
            float stroke = geometry[offset++];
            Path path = path(geometry, offset, count, ellipse, closed);
            offset += count * 3;
            if ((styles[i] >>> 24) != 0) {
                paint.setColor(styles[i]);
                paint.setStyle(Paint.Style.FILL);
                canvas.drawPath(path, paint);
            }
            if ((styles[i + 1] >>> 24) != 0 && stroke > 0) {
                paint.setColor(styles[i + 1]);
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(stroke);
                paint.setStrokeMiter(4);
                paint.setStrokeCap(styles[i + 2] == 1 ? Paint.Cap.ROUND
                        : styles[i + 2] == 2          ? Paint.Cap.SQUARE
                                                      : Paint.Cap.BUTT);
                paint.setStrokeJoin(styles[i + 3] == 1 ? Paint.Join.ROUND
                        : styles[i + 3] == 2           ? Paint.Join.BEVEL
                                                       : Paint.Join.MITER);
                canvas.drawPath(path, paint);
            }
        }
        canvas.restoreToCount(saved);
    }
}
