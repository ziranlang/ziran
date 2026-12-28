package org.ziranlang.sleep.snapshot;

import android.app.Activity;
import android.app.Instrumentation;
import android.graphics.Rect;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;
import org.json.JSONArray;

/** Inspect Sleep's live controls without waiting for a one-second animation gap. */
public final class Snapshot extends Instrumentation {
    private String target;

    @Override public void onCreate(Bundle args) {
        target = args.getString("target");
        start();
    }

    private void collect(AccessibilityNodeInfo node, JSONArray rows) {
        if (node == null) return;
        try {
            if (node.getPackageName() == null || !target.contentEquals(node.getPackageName())) return;
            CharSequence label = node.getText();
            if (label == null || label.length() == 0) label = node.getContentDescription();
            if (label != null && label.length() > 0) {
                Rect bounds = new Rect();
                node.getBoundsInScreen(bounds);
                if (bounds.isEmpty()) return;
                rows.put(new JSONArray().put(label.toString()).put(bounds.left).put(bounds.top)
                        .put(bounds.right).put(bounds.bottom));
            }
            for (int i = 0; i < node.getChildCount(); i++) collect(node.getChild(i), rows);
        } finally {
            node.recycle();
        }
    }

    @Override public void onStart() {
        if (!"xyz.waozi.sleep.ziran".equals(target) && !"xyz.waozi.sleep.moto.debug".equals(target)) {
            finish(Activity.RESULT_CANCELED, new Bundle());
            return;
        }
        JSONArray rows = new JSONArray();
        SystemClock.sleep(300);
        for (int i = 0; i < 12 && rows.length() == 0; i++) {
            collect(getUiAutomation().getRootInActiveWindow(), rows);
            if (rows.length() == 0) SystemClock.sleep(100);
        }
        Bundle result = new Bundle();
        result.putString("rows", rows.toString());
        finish(Activity.RESULT_OK, result);
    }
}
