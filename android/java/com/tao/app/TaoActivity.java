package com.tao.app;

import android.app.NativeActivity;
import android.graphics.Rect;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeProvider;
import java.lang.reflect.Method;

public final class TaoActivity extends NativeActivity {
    private static final int ACTION_CLICK = 0x00000010;
    private static final int ACTION_FOCUS = 0x00000040;
    private static final int ACTION_CLEAR_FOCUS = 0x00000080;

    private TaoAccessibilityView a11yView;
    private int lastRevision = -1;

    static {
        System.loadLibrary("tao");
    }

    private static native int a11yRevision();
    private static native int a11yCount();
    private static native int[] a11yTransform();
    private static native String[] a11yNode(int id);
    private static native boolean a11yAction(int id, int action);

    private final class TaoAccessibilityView extends View {
        TaoAccessibilityView(NativeActivity activity) {
            super(activity);
            setFocusable(true);
            setFocusableInTouchMode(true);
            setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_YES);
        }

        @Override
        public boolean onTouchEvent(android.view.MotionEvent event) {
            return false;
        }

        @Override
        public AccessibilityNodeProvider getAccessibilityNodeProvider() {
            return provider;
        }

        @Override
        protected void onLayout(boolean changed, int left, int top,
                                int right, int bottom) {
            super.onLayout(changed, left, top, right, bottom);
            pollRevision();
        }

        @Override
        public void onPopulateAccessibilityEvent(AccessibilityEvent event) {
            super.onPopulateAccessibilityEvent(event);
            String[] root = a11yNode(0);
            if (root != null) {
                event.getText().clear();
                event.getText().add(root[0]);
                event.setClassName("android.view.View");
            }
        }
    }

    private final AccessibilityNodeProvider provider =
        new AccessibilityNodeProvider() {
            @Override
            public AccessibilityNodeInfo createAccessibilityNodeInfo(
                    int virtualViewId) {
                boolean host = virtualViewId ==
                    AccessibilityNodeProvider.HOST_VIEW_ID;
                String[] data = a11yNode(host ? 0 : virtualViewId);
                return data == null ? null : makeNode(data, host, virtualViewId);
            }

            @Override
            public boolean performAction(
                    int virtualViewId, int action, Bundle arguments) {
                int id = virtualViewId == AccessibilityNodeProvider.HOST_VIEW_ID
                    ? 0 : virtualViewId;
                boolean changed = a11yAction(id, action);
                if (changed && a11yView != null) {
                    a11yView.invalidate();
                    a11yView.sendAccessibilityEvent(
                        AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
                }
                return changed;
            }
        };

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        a11yView = new TaoAccessibilityView(this);
        addContentView(a11yView, new ViewGroup.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.MATCH_PARENT));
    }

    @Override
    protected void onResume() {
        super.onResume();
        pollRevision();
        a11yView.postDelayed(poller, 200);
    }

    @Override
    protected void onPause() {
        super.onPause();
        a11yView.removeCallbacks(poller);
    }

    private final Runnable poller = new Runnable() {
        @Override
        public void run() {
            pollRevision();
            a11yView.postDelayed(this, 200);
        }
    };

    private void pollRevision() {
        int revision = a11yRevision();
        if (revision != lastRevision && a11yView != null && a11yView.isShown()) {
            lastRevision = revision;
            a11yView.invalidate();
            a11yView.sendAccessibilityEvent(
                AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
        }
    }

    private int[] transform() {
        int[] t = a11yTransform();
        if (t == null || t.length != 5 || t[0] <= 0 || t[1] <= 0) return null;
        if (t[2] <= 0) {
            t[2] = Math.min(a11yView.getWidth() / t[0],
                            a11yView.getHeight() / t[1]);
            t[3] = Math.max(0, (a11yView.getWidth() - t[0] * t[2]) / 2);
            t[4] = Math.max(0, (a11yView.getHeight() - t[1] * t[2]) / 2);
        }
        return t;
    }

    private String relationship(String all, String key) {
        if (all == null) return "";
        for (String item : all.split("\\|", -1)) {
            int eq = item.indexOf('=');
            if (eq >= 0 && key.equals(item.substring(0, eq)))
                return item.substring(eq + 1);
        }
        return "";
    }

    private int virtualIdForAttribute(String wanted) {
        if (wanted == null || wanted.length() == 0) return View.NO_ID;
        int count = a11yCount();
        for (int id = 0; id < count; id++) {
            String[] data = a11yNode(id);
            if (data != null && wanted.equals(relationship(data[8], "id")))
                return id;
        }
        return View.NO_ID;
    }

    private boolean hasFlag(String[] flags, String wanted) {
        for (String flag : flags) if (wanted.equals(flag)) return true;
        return false;
    }

    private String classNameFor(String role) {
        if ("button".equals(role) || "link".equals(role))
            return "android.widget.Button";
        if ("textbox".equals(role)) return "android.widget.EditText";
        if ("image".equals(role)) return "android.widget.ImageView";
        if ("text".equals(role) || "heading".equals(role))
            return "android.widget.TextView";
        return "android.view.View";
    }

    private void setNodeRequired(AccessibilityNodeInfo info, boolean required) {
        try {
            Method method = info.getClass().getMethod("setFieldRequired",
                boolean.class);
            method.invoke(info, required);
        } catch (ReflectiveOperationException error) {
            try {
                Method method = info.getClass().getMethod("setRequired",
                    boolean.class);
                method.invoke(info, required);
            } catch (ReflectiveOperationException ignored) {}
        }
    }

    private void setRoleDescription(AccessibilityNodeInfo info, String role) {
        try {
            Method method = info.getClass().getMethod("setRoleDescription",
                CharSequence.class);
            method.invoke(info, role);
        } catch (ReflectiveOperationException ignored) {}
    }

    private AccessibilityNodeInfo makeNode(String[] data, boolean host,
                                           int virtualId) {
        int[] t = transform();
        String[] parts = data[6].split(",");
        String[] flags = data[5].length() == 0 ? new String[0] : data[5].split(",");
        int x, y, w, h, parentId;
        String[] kids;
        int location[] = new int[2];
        Rect local, screen;
        AccessibilityNodeInfo info;
        String role;

        if (t == null || parts.length != 4) return null;
        try {
            x = Integer.parseInt(parts[0]);
            y = Integer.parseInt(parts[1]);
            w = Integer.parseInt(parts[2]);
            h = Integer.parseInt(parts[3]);
            parentId = Integer.parseInt(data[11]);
        } catch (NumberFormatException error) {
            return null;
        }

        local = new Rect(t[3] + x * t[2], t[4] + y * t[2],
                         t[3] + (x + w) * t[2], t[4] + (y + h) * t[2]);
        a11yView.getLocationOnScreen(location);
        screen = new Rect(local);
        screen.offset(location[0], location[1]);

        if (host) {
            info = AccessibilityNodeInfo.obtain(a11yView,
                AccessibilityNodeProvider.HOST_VIEW_ID);
            info.setParent((View) null);
            local.set(0, 0, a11yView.getWidth(), a11yView.getHeight());
            screen.set(local);
            screen.offset(location[0], location[1]);
        } else {
            info = AccessibilityNodeInfo.obtain(a11yView, virtualId);
            if (parentId == 0) info.setParent(a11yView);
            else if (parentId > 0) info.setParent(a11yView, parentId);
            else info.setParent((View) null);
        }

        role = data[1];
        info.setPackageName(getPackageName());
        info.setClassName(classNameFor(role));
        kids = data[4].length() == 0 ? new String[0] : data[4].split(",");
        for (String kid : kids) {
            try {
                info.addChild(a11yView, Integer.parseInt(kid));
            } catch (NumberFormatException error) {
                return null;
            }
        }
        info.setContentDescription(data[0]);
        info.setText("text".equals(role) ? data[0] : null);
        info.setBoundsInParent(local);
        info.setBoundsInScreen(screen);
        info.setVisibleToUser(a11yView.isShown() &&
            a11yView.getLocalVisibleRect(new Rect()));
        info.setEnabled(!hasFlag(flags, "disabled"));
        info.setSelected(hasFlag(flags, "selected"));
        info.setCheckable(role.equals("checkbox") || role.equals("radio") ||
                          hasFlag(flags, "checked"));
        info.setChecked(hasFlag(flags, "checked"));
        info.setClickable(hasFlag(flags, "clickable"));
        info.setFocusable(hasFlag(flags, "focusable"));
        info.setFocused(hasFlag(flags, "focused"));
        info.setEditable("textbox".equals(role) && !hasFlag(flags, "readonly"));
        setNodeRequired(info, hasFlag(flags, "required"));
        info.setAccessibilityFocused(hasFlag(flags, "focused"));

        if (Build.VERSION.SDK_INT >= 28) setRoleDescription(info, role);
        String labelSource = relationship(data[8], "for");
        if (labelSource.length() == 0)
            labelSource = relationship(data[8], "labelledby");
        int labelFor = virtualIdForAttribute(labelSource);
        if (labelFor != View.NO_ID) info.setLabelFor(a11yView, labelFor);
        String describedBy = relationship(data[8], "describedby");
        if (describedBy.length() > 0) {
            int describedId = virtualIdForAttribute(describedBy);
            if (describedId != View.NO_ID) {
                String[] described = a11yNode(describedId);
                if (described != null && described[0].length() > 0)
                    info.setContentDescription(data[0] + ", " + described[0]);
            }
        }

        if (hasFlag(flags, "clickable")) info.addAction(ACTION_CLICK);
        if (hasFlag(flags, "focusable")) {
            info.addAction(ACTION_FOCUS);
            info.addAction(ACTION_CLEAR_FOCUS);
        }
        return info;
    }
}
