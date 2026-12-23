package com.ziran.app;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ResolveInfo;
import android.content.res.TypedArray;
import android.graphics.Rect;
import android.graphics.drawable.Drawable;
import android.os.Build;
import android.view.ActionMode;
import android.view.HapticFeedbackConstants;
import android.view.Menu;
import android.view.MenuItem;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ImageView;
import java.util.Arrays;
import java.util.concurrent.atomic.AtomicReference;

/** The handles and the menu of selected text, as Android's own text views have them. */
final class TextSelection {
    /** What the program's window does. Every call but the text is for its thread. */
    interface Text {
        void grip(boolean last, int x, int y, boolean taken);
        void all();
        void clear();
        String selected();
    }

    private static final int COPY = 1, SHARE = 2, ALL = 3, OTHER = 10;
    // Longer than the menu can hide at once; every move asks again.
    private static final long HIDDEN = 3000;

    private final ViewGroup host;
    private final Text text;
    private final Handle[] handles = new Handle[2];
    private int[] places;
    private float scale, left, top;
    private ActionMode menu;
    private boolean closing;

    TextSelection(ViewGroup host, Text text) {
        this.host = host;
        this.text = text;
    }

    /** A long press has selected a word. */
    void begin() {
        host.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
    }

    /** Where both ends are, as zx_ui_text_ends says, or null without a selection. */
    void show(int[] next, float scale, float left, float top) {
        if (Arrays.equals(places, next) && scale == this.scale)
            return;
        places = next;
        this.scale = scale;
        this.left = left;
        this.top = top;
        if (next == null) {
            for (Handle handle : handles)
                if (handle != null)
                    handle.setVisibility(View.GONE);
            if (menu != null) {
                closing = true;
                menu.finish();
                closing = false;
            }
            return;
        }
        for (int i = 0; i < 2; i++) {
            if (handles[i] == null) {
                handles[i] = new Handle(i == 1);
                host.addView(handles[i]);
            }
            handles[i].place();
        }
        if (menu == null)
            menu = Build.VERSION.SDK_INT >= 23
                ? host.startActionMode(new Floating(), ActionMode.TYPE_FLOATING)
                : host.startActionMode(actions);
        else if (Build.VERSION.SDK_INT >= 23)
            menu.invalidateContentRect();
    }

    /** Back ends the selection. Returns whether there was one. */
    boolean dismiss() {
        if (menu == null)
            return false;
        menu.finish();
        return true;
    }

    void layout() {
        for (Handle handle : handles)
            if (handle != null)
                handle.arrange();
    }

    private void hideMenu(boolean hidden) {
        if (menu != null && Build.VERSION.SDK_INT >= 23)
            menu.hide(hidden ? HIDDEN : 0);
    }

    /** A finger lifted that was selecting: the menu comes back. */
    void rest() {
        hideMenu(false);
    }

    /** A finger is selecting: the menu is out of its way. */
    void busy() {
        hideMenu(true);
    }

    private Rect bounds() {
        int[] p = places;
        // Away from the view, Android hides the menu.
        if (p == null || (p[3] != 1 && p[3] == p[7]))
            return new Rect(0, -10000, 1, -9999);
        // From one line to another the text reaches over the whole width.
        boolean one = p[1] == p[5];
        float from = one ? Math.min(p[0], p[4]) * scale + left : 0;
        float to = one ? Math.max(p[0], p[4]) * scale + left : host.getWidth();
        Rect area = new Rect((int) from, (int) (p[1] * scale + top), (int) to,
            (int) (p[6] * scale + top));
        // Below the handles, when there is no room above the text.
        for (Handle handle : handles)
            if (handle != null && handle.getVisibility() == View.VISIBLE)
                area.bottom = Math.max(area.bottom, handle.getBottom());
        return area;
    }

    private final class Handle extends ImageView {
        private final boolean last;
        private final int hot, across, down;
        private float fingerX, fingerY, lineY, slack;
        private final AtomicReference<Runnable> move = new AtomicReference<>();

        Handle(boolean last) {
            super(host.getContext());
            this.last = last;
            TypedArray look = host.getContext().obtainStyledAttributes(
                new int[] {last ? android.R.attr.textSelectHandleRight
                                : android.R.attr.textSelectHandleLeft});
            Drawable picture = look.getDrawable(0);
            look.recycle();
            setImageDrawable(picture);
            across = picture.getIntrinsicWidth();
            down = picture.getIntrinsicHeight();
            // Where the tip of Android's pictures is.
            hot = last ? across / 4 : across * 3 / 4;
        }

        void place() {
            int at = last ? 4 : 0;
            setVisibility(places[at + 3] == 1 ? VISIBLE : INVISIBLE);
            arrange();
        }

        void arrange() {
            if (places == null)
                return;
            int at = last ? 4 : 0;
            int x = Math.round(places[at] * scale + left) - hot,
                y = Math.round(places[at + 2] * scale + top);
            layout(x, y, x + across, y + down);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            int action = event.getActionMasked();
            float x = event.getRawX(), y = event.getRawY();
            if (action == MotionEvent.ACTION_DOWN) {
                fingerX = x - getLeft();
                fingerY = y;
                int at = last ? 4 : 0;
                lineY = (places[at + 1] + places[at + 2]) * scale / 2;
                slack = (places[at + 2] - places[at + 1]) * scale / 2;
                busy();
            } else if (action == MotionEvent.ACTION_UP
                || action == MotionEvent.ACTION_CANCEL) {
                CheckedRuntime.post(() -> host.post(TextSelection.this::rest));
                return true;
            } else if (action != MotionEvent.ACTION_MOVE)
                return true;
            // The end changes its line after the way of a whole one, as in Android.
            float way = y - fingerY;
            way = way > 0 ? Math.max(0, way - slack) : Math.min(0, way + slack);
            boolean taken = action == MotionEvent.ACTION_DOWN;
            int toX = Math.round((x - fingerX + hot - left) / scale),
                toY = Math.round((lineY + way) / scale);
            if (taken) {
                CheckedRuntime.post(() -> text.grip(last, toX, toY, true));
                return true;
            }
            busy();
            if (move.getAndSet(() -> text.grip(last, toX, toY, false)) == null)
                CheckedRuntime.post(() -> move.getAndSet(null).run());
            return true;
        }
    }

    private final ActionMode.Callback actions = new ActionMode.Callback() {
        @Override
        public boolean onCreateActionMode(ActionMode mode, Menu items) {
            items.add(0, COPY, 0, android.R.string.copy)
                .setAlphabeticShortcut('c')
                .setShowAsAction(MenuItem.SHOW_AS_ACTION_ALWAYS);
            int share = host.getResources().getIdentifier("share", "string", "android");
            if (share != 0)
                items.add(0, SHARE, 1, share)
                    .setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM);
            items.add(0, ALL, 2, android.R.string.selectAll)
                .setAlphabeticShortcut('a')
                .setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM);
            if (Build.VERSION.SDK_INT >= 23)
                addOthers(items);
            return true;
        }

        // What other apps offer for text, such as a translation.
        private void addOthers(Menu items) {
            android.content.pm.PackageManager apps =
                host.getContext().getPackageManager();
            Intent wanted =
                new Intent(Intent.ACTION_PROCESS_TEXT).setType("text/plain");
            int at = OTHER;
            for (ResolveInfo app : apps.queryIntentActivities(wanted, 0)) {
                if (!app.activityInfo.exported)
                    continue;
                items.add(0, at, at, app.loadLabel(apps))
                    .setIntent(new Intent(wanted)
                                   .setClassName(app.activityInfo.packageName,
                                       app.activityInfo.name)
                                   .putExtra(Intent.EXTRA_PROCESS_TEXT_READONLY, true))
                    .setShowAsAction(MenuItem.SHOW_AS_ACTION_NEVER);
                at++;
            }
        }

        @Override
        public boolean onPrepareActionMode(ActionMode mode, Menu items) {
            return false;
        }

        @Override
        public boolean onActionItemClicked(ActionMode mode, MenuItem item) {
            if (item.getItemId() == ALL) {
                CheckedRuntime.post(text::all);
                return true;
            }
            String chosen = CheckedRuntime.call(text::selected);
            Context context = host.getContext();
            if (chosen != null && item.getItemId() == COPY)
                ((ClipboardManager) context.getSystemService(Context.CLIPBOARD_SERVICE))
                    .setPrimaryClip(ClipData.newPlainText(null, chosen));
            else if (chosen != null && item.getItemId() == SHARE)
                context.startActivity(Intent.createChooser(
                    new Intent(Intent.ACTION_SEND)
                        .setType("text/plain")
                        .putExtra(Intent.EXTRA_TEXT, chosen),
                    null));
            else if (chosen != null && item.getIntent() != null)
                context.startActivity(new Intent(item.getIntent())
                                          .putExtra(Intent.EXTRA_PROCESS_TEXT, chosen));
            mode.finish();
            return true;
        }

        @Override
        public void onDestroyActionMode(ActionMode mode) {
            menu = null;
            if (!closing)
                CheckedRuntime.post(text::clear);
        }
    };

    private final class Floating extends ActionMode.Callback2 {
        @Override
        public boolean onCreateActionMode(ActionMode mode, Menu items) {
            return actions.onCreateActionMode(mode, items);
        }

        @Override
        public boolean onPrepareActionMode(ActionMode mode, Menu items) {
            return actions.onPrepareActionMode(mode, items);
        }

        @Override
        public boolean onActionItemClicked(ActionMode mode, MenuItem item) {
            return actions.onActionItemClicked(mode, item);
        }

        @Override
        public void onDestroyActionMode(ActionMode mode) {
            actions.onDestroyActionMode(mode);
        }

        @Override
        public void onGetContentRect(ActionMode mode, View view, Rect area) {
            area.set(bounds());
        }
    }
}
