package com.ziran.app;

import android.app.Activity;
import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Region;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import java.lang.reflect.InvocationTargetException;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Iterator;
import java.util.Map;

/**
 * Android views in the places of scene elements. An element asks for one with the
 * property nativeView="Service/mode/token". The class com.ziran.app.Service makes and
 * frees it:
 *
 *   public static View create(Activity activity, int mode, long token)
 *   public static void release(View view)
 *
 * The class is found by name, so only apps that use a service contain it. A view lives
 * as long as some element carries its text, however often the scene is built again. Use
 * views that draw into the window, such as TextureView: a SurfaceView has a layer of
 * its own, which neither clips nor lies below a dialog.
 */
final class NativeViews extends FrameLayout {
    private final Activity activity;
    private final Map<String, Slot> slots = new HashMap<>();

    NativeViews(Activity activity) {
        super(activity);
        this.activity = activity;
    }

    /** Three strings for each view: its text, its place and what covers it. */
    void show(String[] views) {
        int count = views == null ? 0 : views.length / 3;
        HashSet<String> kept = new HashSet<>();
        for (int i = 0; i < count; i++)
            if (!kept.add(views[i * 3]))
                throw new IllegalStateException(
                    "two elements show the native view " + views[i * 3]);
        // A camera has one owner: free the old views before making new ones.
        Iterator<Map.Entry<String, Slot>> old = slots.entrySet().iterator();
        while (old.hasNext()) {
            Map.Entry<String, Slot> entry = old.next();
            if (kept.contains(entry.getKey()))
                continue;
            Slot slot = entry.getValue();
            old.remove();
            removeView(slot);
            slot.removeAllViews();
            call(slot.service, "release", new Class<?>[] {View.class}, slot.shown);
        }
        for (int i = 0; i < count; i++) {
            String name = views[i * 3];
            Slot slot = slots.get(name);
            if (slot == null) {
                slot = create(name);
                slots.put(name, slot);
                addView(slot, new LayoutParams(-1, -1));
            }
            slot.place(views[i * 3 + 1], views[i * 3 + 2]);
        }
    }

    private Slot create(String name) {
        String[] parts = name.split("/", -1);
        if (parts.length != 3 || !parts[0].matches("[A-Za-z][A-Za-z0-9]*"))
            throw new IllegalArgumentException(
                "a native view needs Service/mode/token, not " + name);
        Class<?> service;
        try {
            service = Class.forName("com.ziran.app." + parts[0]);
        } catch (ClassNotFoundException error) {
            throw new IllegalStateException(
                "this app has no service for the native view " + name, error);
        }
        View view = (View) call(service, "create",
            new Class<?>[] {Activity.class, int.class, long.class}, activity,
            Integer.parseInt(parts[1]), Long.parseLong(parts[2]));
        if (view == null)
            throw new IllegalStateException(parts[0] + ".create returned no view");
        return new Slot(activity, service, view);
    }

    private static Object call(
        Class<?> service, String name, Class<?>[] types, Object... values) {
        try {
            return service.getMethod(name, types).invoke(null, values);
        } catch (InvocationTargetException error) {
            Throwable cause = error.getCause();
            if (cause instanceof RuntimeException)
                throw (RuntimeException) cause;
            if (cause instanceof Error)
                throw (Error) cause;
            throw new IllegalStateException(service.getName() + "." + name, cause);
        } catch (ReflectiveOperationException error) {
            throw new IllegalStateException(
                service.getName() + " has no usable " + name, error);
        }
    }

    /**
     * One view. It covers the window and draws its child in the element's coordinates.
     */
    private static final class Slot extends ViewGroup {
        final Class<?> service;
        final View shown;
        private String place = "", cover = "";
        private float[] box = new float[SHAPE], limits = new float[6];
        // What shows of the view, in window pixels, and the colors of the backdrops
        // above it, each without what lies above that one.
        private final Path visible = new Path();
        private final Region touchable = new Region();
        private Path[] shades = {};
        private int[] colors = {};
        private final Matrix forward = new Matrix(), inverse = new Matrix();
        private boolean invertible;

        Slot(Context context, Class<?> service, View shown) {
            super(context);
            this.service = service;
            this.shown = shown;
            setWillNotDraw(true);
            addView(shown);
        }

        void place(String nextPlace, String nextCover) {
            if (place.equals(nextPlace) && cover.equals(nextCover))
                return;
            place = nextPlace;
            cover = nextCover;
            String[] fields = place.split(",");
            float width = box[2], height = box[3];
            box = numbers(fields, 0, SHAPE);
            limits = numbers(fields, SHAPE, 6);
            // A view without a visible part keeps its place and its surface.
            setVisibility(limits[2] > 0 && limits[3] > 0 ? VISIBLE : INVISIBLE);
            setAlpha(limits[4]);
            // A scrolled view only draws elsewhere.
            if (isLaidOut() && width == box[2] && height == box[3])
                arrange();
            else
                requestLayout();
        }

        @Override
        protected void onMeasure(int width, int height) {
            setMeasuredDimension(
                MeasureSpec.getSize(width), MeasureSpec.getSize(height));
            shown.measure(exactly(box[2] * scaleX()), exactly(box[3] * scaleY()));
        }

        private static int exactly(float size) {
            return MeasureSpec.makeMeasureSpec(
                Math.max(1, Math.round(size)), MeasureSpec.EXACTLY);
        }

        // The GPU stretches the integer scene over the whole pixels of the window.
        private float scaleX() {
            return scale(getMeasuredWidth());
        }

        private float scaleY() {
            return scale(getMeasuredHeight());
        }

        private float scale(int pixels) {
            float density = getResources().getDisplayMetrics().density;
            return pixels > 0 ? (float) pixels / SceneViewport.extent(pixels, density)
                              : density;
        }

        @Override
        protected void onLayout(
            boolean changed, int left, int top, int right, int bottom) {
            shown.layout(0, 0, shown.getMeasuredWidth(), shown.getMeasuredHeight());
            arrange();
        }

        private void arrange() {
            float sx = scaleX(), sy = scaleY();
            forward.setScale(box[2] / Math.max(1, shown.getMeasuredWidth()),
                box[3] / Math.max(1, shown.getMeasuredHeight()));
            forward.postTranslate(box[0], box[1]);
            forward.postConcat(window(box, sx, sy));
            invertible = forward.invert(inverse);
            visible.set(shape(box, sx, sy));
            Path clip = new Path();
            clip.addRect((float) Math.round(limits[0] * sx),
                (float) Math.round(limits[1] * sy),
                (float) Math.round((limits[0] + limits[2]) * sx),
                (float) Math.round((limits[1] + limits[3]) * sy), Path.Direction.CW);
            visible.op(clip, Path.Op.INTERSECT);
            cover(sx, sy);
            touchable.setEmpty();
            if (limits[5] != 0) {
                RectF bounds = new RectF();
                visible.computeBounds(bounds, true);
                Rect outer = new Rect();
                bounds.roundOut(outer);
                touchable.setPath(visible, new Region(outer));
            }
            invalidate();
        }

        private void cover(float sx, float sy) {
            String[] layers = cover.isEmpty() ? new String[0] : cover.split(";");
            shades = new Path[layers.length];
            colors = new int[layers.length];
            for (int i = 0; i < layers.length; i++) {
                String[] fields = layers[i].split(",");
                // The scene has RGBA colors, Android ARGB.
                colors[i] = Integer.rotateRight((int) Long.parseLong(fields[0]), 8);
                shades[i] = new Path(visible);
                Path above = shape(numbers(fields, 1, SHAPE), sx, sy);
                visible.op(above, Path.Op.DIFFERENCE);
                for (int j = 0; j <= i; j++)
                    shades[j].op(above, Path.Op.DIFFERENCE);
            }
        }

        @Override
        protected void dispatchDraw(Canvas canvas) {
            if (!invertible || visible.isEmpty())
                return;
            int saved = canvas.save();
            canvas.clipPath(visible);
            canvas.concat(forward);
            super.dispatchDraw(canvas);
            canvas.restoreToCount(saved);
            for (int i = 0; i < shades.length; i++) {
                if (colors[i] >>> 24 == 0)
                    continue;
                saved = canvas.save();
                canvas.clipPath(shades[i]);
                canvas.drawColor(colors[i]);
                canvas.restoreToCount(saved);
            }
        }

        // A view that ignores a press leaves it to the scene, so a list still scrolls.
        @Override
        public boolean dispatchTouchEvent(MotionEvent event) {
            if (!invertible
                || (event.getActionMasked() == MotionEvent.ACTION_DOWN
                    && !touchable.contains((int) Math.floor(event.getX()),
                        (int) Math.floor(event.getY()))))
                return false;
            MotionEvent local = MotionEvent.obtain(event);
            try {
                local.transform(inverse);
                return super.dispatchTouchEvent(local);
            } finally {
                local.recycle();
            }
        }
    }

    /** x, y, width, height, eight corner radii and the transform into the window. */
    private static final int SHAPE = 18;

    private static float[] numbers(String[] fields, int from, int count) {
        float[] out = new float[count];
        for (int i = 0; i < count; i++)
            out[i] = Float.parseFloat(fields[from + i]);
        return out;
    }

    private static Matrix window(float[] shape, float sx, float sy) {
        float[] values = new float[9];
        System.arraycopy(shape, 12, values, 0, 6);
        values[8] = 1;
        Matrix matrix = new Matrix();
        matrix.setValues(values);
        matrix.postScale(sx, sy);
        return matrix;
    }

    private static Path shape(float[] shape, float sx, float sy) {
        Path path = new Path();
        if (shape[2] <= 0 || shape[3] <= 0)
            return path;
        path.addRoundRect(
            new RectF(shape[0], shape[1], shape[0] + shape[2], shape[1] + shape[3]),
            java.util.Arrays.copyOfRange(shape, 4, 12), Path.Direction.CW);
        path.transform(window(shape, sx, sy));
        return path;
    }
}
