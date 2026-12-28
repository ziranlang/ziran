package com.ziran.app;

import android.os.Build;
import android.view.accessibility.AccessibilityNodeInfo;

/** Map the shared host's checked and pressed states without a UI library dependency. */
final class CheckedState {
    static void apply(AccessibilityNodeInfo info, int flags) {
        int checked = (flags & 4096) != 0 ? 2 : (flags & (2 | 1048576)) != 0 ? 1 : 0;
        if (Build.VERSION.SDK_INT >= 36)
            Api36.apply(info, checked);
        else {
            info.setChecked(checked == 1);
            // The same representation read by current AndroidX accessibility
            // services on platforms predating the integer checked-state API.
            info.getExtras().putInt(
                "androidx.view.accessibility.AccessibilityNodeInfoCompat.CHECKED_KEY",
                checked);
        }
    }
    private static final class Api36 {
        static void apply(AccessibilityNodeInfo info, int checked) {
            info.setChecked(checked);
        }
    }
}
