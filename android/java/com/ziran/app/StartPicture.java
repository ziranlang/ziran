package com.ziran.app;

import android.app.Activity;
import android.content.res.TypedArray;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.ViewTreeObserver;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.ImageView;

/**
 * Keeps Android's start picture until the app shows its first one. Android removes it
 * when the window first draws, so the window waits. The app's surface does not.
 */
final class StartPicture implements ViewTreeObserver.OnPreDrawListener {
    // The window gets no keys while it waits. Android calls an app that leaves the Back
    // key waiting for five seconds unresponsive.
    private static final int LIMIT_MS = 4_000;
    // The size of the icon in the start picture of Android 12 and later.
    private static final int ICON_DP = 160;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable limit = this::takeOver;
    private final Activity activity;
    private final View window;
    private boolean drawing;
    private View cover;

    StartPicture(Activity activity) {
        this.activity = activity;
        window = activity.getWindow().getDecorView();
        window.getViewTreeObserver().addOnPreDrawListener(this);
        handler.postDelayed(limit, LIMIT_MS);
    }

    @Override
    public boolean onPreDraw() {
        return drawing;
    }

    /** The app shows its own picture. */
    void end() {
        draw();
        // The window has to draw without its own empty content first.
        if (cover != null)
            window.postOnAnimation(() -> window.postOnAnimation(this::remove));
    }

    /** Nobody sees the app any more. */
    void stop() {
        draw();
        remove();
    }

    private void remove() {
        if (cover != null)
            activity.getWindowManager().removeViewImmediate(cover);
        cover = null;
    }

    private void draw() {
        if (drawing)
            return;
        drawing = true;
        handler.removeCallbacks(limit);
        window.getViewTreeObserver().removeOnPreDrawListener(this);
        window.invalidate();
    }

    // A game draws on the window itself, so the same picture goes on in one above it.
    // Keys and touches pass by.
    private void takeOver() {
        if (window.getWindowToken() != null && !activity.isFinishing()) {
            WindowManager.LayoutParams place = new WindowManager.LayoutParams(-1, -1,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                    | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                    | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN
                    | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS,
                PixelFormat.OPAQUE);
            place.token = window.getWindowToken();
            cover = picture();
            activity.getWindowManager().addView(cover, place);
        }
        draw();
    }

    private View picture() {
        FrameLayout picture = new FrameLayout(activity);
        picture.setImportantForAccessibility(
            View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        background(picture, android.R.attr.windowBackground);
        if (Build.VERSION.SDK_INT >= 31) {
            background(picture, android.R.attr.windowSplashScreenBackground);
            ImageView icon = new ImageView(activity);
            icon.setImageDrawable(
                activity.getApplicationInfo().loadIcon(activity.getPackageManager()));
            int size = Math.round(
                ICON_DP * activity.getResources().getDisplayMetrics().density);
            picture.addView(
                icon, new FrameLayout.LayoutParams(size, size, Gravity.CENTER));
        }
        return picture;
    }

    private void background(View picture, int attribute) {
        TypedArray style = activity.obtainStyledAttributes(new int[] {attribute});
        if (style.hasValue(0))
            picture.setBackground(style.getDrawable(0));
        style.recycle();
    }
}
