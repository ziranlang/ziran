package com.ziran.app;

import android.os.Build;
import android.view.View;
import android.view.WindowInsets;

/** Check the renderer's root padding against a live Android window. */
public final class InsetsProbe {
    @SuppressWarnings("deprecation")
    public static boolean verify(View decor) {
        WindowInsets insets = decor.getRootWindowInsets();
        if (insets == null)
            return false;
        View root = new View(decor.getContext());
        ZxActivity.applyContentInsets(root, insets);
        ZxActivity.applyContentInsets(root, insets);
        if (Build.VERSION.SDK_INT >= 30) {
            android.graphics.Insets bars =
                insets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            return bars.top + bars.bottom > 0 && root.getPaddingLeft() == bars.left
                && root.getPaddingTop() == bars.top
                && root.getPaddingRight() == bars.right
                && root.getPaddingBottom() == bars.bottom;
        }
        return insets.getSystemWindowInsetTop() + insets.getSystemWindowInsetBottom()
            > 0
            && root.getPaddingLeft() == insets.getSystemWindowInsetLeft()
            && root.getPaddingTop() == insets.getSystemWindowInsetTop()
            && root.getPaddingRight() == insets.getSystemWindowInsetRight()
            && root.getPaddingBottom()
            == Math.min(
                insets.getSystemWindowInsetBottom(), insets.getStableInsetBottom());
    }
}
