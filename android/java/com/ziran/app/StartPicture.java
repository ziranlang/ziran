package com.ziran.app;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.view.ViewTreeObserver;

/**
 * Keeps Android's start picture until the app shows its first one. Android removes it
 * when the window first draws, so the window waits. The app's surface does not.
 */
final class StartPicture implements ViewTreeObserver.OnPreDrawListener {
    // The window gets no keys while it waits. Android calls an app that leaves the Back
    // key waiting for five seconds unresponsive.
    private static final int LIMIT_MS = 4_000;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable limit = this::end;
    private final View window;
    private boolean ended;

    StartPicture(Activity activity) {
        window = activity.getWindow().getDecorView();
        window.getViewTreeObserver().addOnPreDrawListener(this);
        handler.postDelayed(limit, LIMIT_MS);
    }

    @Override
    public boolean onPreDraw() {
        return ended;
    }

    void end() {
        if (ended)
            return;
        ended = true;
        handler.removeCallbacks(limit);
        window.getViewTreeObserver().removeOnPreDrawListener(this);
        window.invalidate();
    }
}
