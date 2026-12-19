package org.ziranlang.grid;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.MotionEvent;
import android.view.PixelCopy;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import java.util.concurrent.ArrayBlockingQueue;
import java.util.concurrent.TimeUnit;

/** Identical instrumentation for both apps. Read only the test activity's own content. */
public class GridProbe extends Instrumentation {
    private Activity activity;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ArrayBlockingQueue<Integer> copies = new ArrayBlockingQueue<>(1);
    private final Bitmap pixels =
        Bitmap.createBitmap(144, 144, Bitmap.Config.ARGB_8888);
    private Rect grid;
    // A renderer that draws into a SurfaceView composites a separate surface;
    // the window surface alone never contains that content, so the grid is
    // read from the SurfaceView whenever the activity hosts one that covers it.
    private SurfaceView renderer;
    private Rect read;

    @Override
    public void onCreate(Bundle args) {
        start();
    }

    private boolean active(int pattern, int x, int y) {
        switch (pattern) {
            case -1:
                return false;
            case 0:
                return x == 5 && y == 5;
            case 1:
                return y == 5;
            case 2:
                return x == 5;
            case 3:
                return x == y;
            case 4:
                return x == 0 || y == 0 || x == 11 || y == 11;
            case 5:
                return (x + y) % 2 == 0;
            case 6:
                return y % 2 == 0;
            case 7:
                return true;
            default:
                throw new IllegalArgumentException();
        }
    }

    private boolean matches(int pattern) {
        for (int y = 0; y < 12; y++) {
            for (int x = 0; x < 12; x++) {
                int expected = active(pattern, x, y) ? 0xfff09532 : 0xff2764cf;
                if (pixels.getPixel(x * 12 + 6, y * 12 + 6) != expected)
                    return false;
            }
        }
        return true;
    }

    private void request() {
        runOnMainSync(() -> {
            try {
                if (renderer == null)
                    PixelCopy.request(activity.getWindow(), read, pixels,
                        copies::add, main);
                else
                    PixelCopy.request(renderer, read, pixels, copies::add, main);
            } catch (RuntimeException invalid) {
                copies.add(PixelCopy.ERROR_SOURCE_INVALID);
            }
        });
    }

    private void awaitGrid(int pattern) throws Exception {
        long end = SystemClock.uptimeMillis() + 10000;
        do {
            request();
            Integer status = copies.poll(2, TimeUnit.SECONDS);
            if (status == null)
                throw new IllegalStateException("Readback timed out");
            if (status == PixelCopy.SUCCESS && matches(pattern))
                return;
            SystemClock.sleep(4);
        } while (SystemClock.uptimeMillis() < end);
        throw new IllegalStateException("Wrong grid for pattern " + pattern + " at "
            + grid + ": " + Integer.toHexString(pixels.getPixel(6, 6)) + ", "
            + Integer.toHexString(pixels.getPixel(66, 66)));
    }

    private double tap(int pattern) throws Exception {
        SystemClock.sleep(80);
        long start = System.nanoTime();
        runOnMainSync(() -> {
            long now = SystemClock.uptimeMillis();
            for (int action :
                new int[] {MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP}) {
                MotionEvent event = MotionEvent.obtain(
                    now, now, action, grid.centerX(), grid.centerY(), 0);
                activity.dispatchTouchEvent(event);
                event.recycle();
            }
        });
        awaitGrid(pattern);
        return (System.nanoTime() - start) / 1000000.0;
    }

    private SurfaceView covering(View view) {
        if (view instanceof SurfaceView) {
            int[] at = new int[2];
            view.getLocationInWindow(at);
            Rect bounds = new Rect(at[0], at[1], at[0] + view.getWidth(),
                at[1] + view.getHeight());
            if (bounds.contains(grid))
                return (SurfaceView) view;
        }
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                SurfaceView found = covering(group.getChildAt(i));
                if (found != null)
                    return found;
            }
        }
        return null;
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        try {
            String target = getTargetContext().getPackageName();
            Intent intent =
                getTargetContext().getPackageManager().getLaunchIntentForPackage(
                    target);
            activity = startActivitySync(intent);
            waitForIdleSync();
            runOnMainSync(() -> {
                View content = activity.findViewById(android.R.id.content);
                int[] origin = new int[2];
                content.getLocationInWindow(origin);
                int side = Math.round(
                    288 * content.getResources().getDisplayMetrics().density);
                grid =
                    new Rect(origin[0], origin[1], origin[0] + side, origin[1] + side);
                renderer = covering(content);
                read = new Rect(grid);
                if (renderer != null) {
                    int[] at = new int[2];
                    renderer.getLocationInWindow(at);
                    read.offset(-at[0], -at[1]);
                }
            });
            awaitGrid(-1);
            StringBuilder times = new StringBuilder();
            for (int pattern = 0; pattern < 8; pattern++) {
                for (int sample = -2; sample < 5; sample++) {
                    double elapsed = tap(pattern);
                    if (sample >= 0)
                        times.append(elapsed).append(' ');
                    tap(-1);
                }
            }
            result.putString("samples", times.toString());
            finish(Activity.RESULT_OK, result);
        } catch (Exception failure) {
            result.putString("failure", failure.toString());
            finish(Activity.RESULT_CANCELED, result);
        }
    }
}
