package com.ziran.app;

import static org.junit.Assert.*;
import static org.robolectric.util.ReflectionHelpers.*;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Rect;
import android.os.Bundle;
import android.text.Layout;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.View.MeasureSpec;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.widget.EditText;
import android.widget.FrameLayout;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.concurrent.Callable;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.Robolectric;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;
import org.robolectric.annotation.Implementation;
import org.robolectric.annotation.Implements;
import org.robolectric.shadows.ShadowActivity;

/** Robolectric 4.16, JUnit 4.13.2. Use the real EditText and its InputConnection. */
@RunWith(RobolectricTestRunner.class)
@Config(sdk = {28, 34, 36}, manifest = Config.NONE,
    shadows = {LongEditorTest.Bridge.class, LongEditorTest.Queue.class})
@GraphicsMode(GraphicsMode.Mode.NATIVE)
public class LongEditorTest {
    private static final String PASTE = "Line of diary 🌅\n".repeat(180);
    private static final int MID = PASTE.length() / 2 + 5;
    private Host host;
    private EditText editor;
    private InputConnection ime;

    private String[] overlays(String text, String transform, String... surfaces) {
        String[] in = Arrays.copyOf(
            field("diary-entry-text", text, 0, 0, 0, 0, 180), 41 + surfaces.length);
        in[40] = transform;
        in[7] = "4800"; // Content-sized editor; its parent owns viewport scrolling.
        System.arraycopy(surfaces, 0, in, 41, surfaces.length);
        return in;
    }

    private void overlayFrame(String[] in, int revision) {
        callInstanceMethod(host, "applyEditor", ClassParameter.from(String[].class, in),
            ClassParameter.from(int.class, revision));
        layout();
    }

    private static final String PANEL =
        "40,40,120,100,30,30,30,30,30,30,30,30,1,0,0,0,1,0";

    private int delivered;
    private void sceneReceiver() {
        delivered = 0;
        View scene = new View(host);
        scene.setBackgroundColor(Color.GREEN);
        scene.setOnTouchListener((v, event) -> {
            delivered++;
            return true;
        });
        host.box.addView(scene, 0, new FrameLayout.LayoutParams(-1, -1));
        overlayFrame(overlays(PASTE, ""), revision());
        editor.setBackgroundColor(Color.RED);
        editor.scrollTo(0, 0);
        assertEquals(Color.RED, pixel(210, 90));
    }

    private int pixel(int x, int y) {
        Bitmap image = Bitmap.createBitmap(390, 400, Bitmap.Config.ARGB_8888);
        try {
            host.box.draw(new Canvas(image));
            return image.getPixel(x, y);
        } finally {
            image.recycle();
        }
    }

    private int inkUnderPanel() {
        Bitmap image = Bitmap.createBitmap(390, 400, Bitmap.Config.ARGB_8888);
        try {
            host.box.draw(new Canvas(image));
            int count = 0;
            for (int y = 65; y < 115; y++) {
                for (int x = 75; x < 125; x++) {
                    int color = image.getPixel(x, y);
                    if (color != Color.RED && color != Color.GREEN)
                        count++;
                }
            }
            return count;
        } finally {
            image.recycle();
        }
    }

    @Test
    public void newlyTypedGlyphsStayUnderPlayer() {
        sceneReceiver();
        assertTrue(ime.setSelection(0, editor.length()));
        assertTrue(ime.commitText("WWWWWWWWWWWWWWWWWWWWWWWWWWWW\n".repeat(8), 1));
        layout();
        assertTrue("real newly typed glyphs must be drawn", inkUnderPanel() > 0);
        String text = editor.getText().toString();
        overlayFrame(overlays(text, "", PANEL), revision());
        assertEquals(0, inkUnderPanel());
        assertTrue(ime.commitText("x", 1));
        assertEquals(0, inkUnderPanel());
        assertEquals(text + "x", editor.getText().toString());
    }

    private void tap(int x, int y) {
        for (int action : new int[] {MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP}) {
            touch(action, x, y);
        }
    }

    private void touch(int action, int x, int y) {
        MotionEvent e = MotionEvent.obtain(100, 120, action, x, y, 0);
        e.setSource(android.view.InputDevice.SOURCE_TOUCHSCREEN);
        try {
            assertTrue(host.box.dispatchTouchEvent(e));
        } finally {
            e.recycle();
        }
    }

    @Test
    public void overlayPixelsAndTouchUseRoundedTransformedWindowGeometry() {
        sceneReceiver();
        // Rotate the upper surface by 90 degrees and translate it. The editor
        // has its own translation, which must not also move the cutout.
        String rotated = PANEL.replace("1,0,0,0,1,0", "0,-1,230,1,0,0");
        overlayFrame(overlays(PASTE, "1,0,10,0,1,0", rotated), revision());
        assertEquals(Color.GREEN, pixel(140, 90));
        assertEquals(Color.RED, pixel(189, 41)); // rounded corner is outside
        assertEquals(Color.RED, pixel(210, 90));
        tap(140, 90);
        assertEquals(2, delivered);
        tap(189, 41);
        assertEquals(2, delivered);
        assertEquals(PASTE, editor.getText().toString());
    }

    @Test
    public void movingAndDismissingOverlayDuringImeKeepsDraftAndSelection() {
        sceneReceiver();
        overlayFrame(overlays(PASTE, "", PANEL), revision());
        ime.setSelection(MID, MID);
        int stale = revision();
        assertTrue(ime.setComposingText("draft", 1));
        String draft = editor.getText().toString();
        int anchor = editor.getSelectionStart(), caret = editor.getSelectionEnd();
        Object params = editor.getLayoutParams();
        Object path = getField(getField(host, "editorLayer"), "overlayLayout");
        overlayFrame(overlays(PASTE, "", PANEL), stale);
        assertSame(path, getField(getField(host, "editorLayer"), "overlayLayout"));
        assertEquals(Color.GREEN, pixel(140, 90));
        String moved = PANEL.replace("1,0,0,0,1,0", "1,0,170,0,1,0");
        overlayFrame(overlays(PASTE, "", moved), stale);
        assertEquals(Color.RED, pixel(140, 90));
        assertEquals(Color.GREEN, pixel(270, 90));
        tap(270, 90);
        assertEquals(2, delivered);
        // Dismissal is scene state, independent of text acknowledgment.
        overlayFrame(overlays(PASTE, ""), stale);
        assertEquals(Color.RED, pixel(270, 90));
        assertSame(params, editor.getLayoutParams());
        assertEquals(draft, editor.getText().toString());
        assertEquals(anchor, editor.getSelectionStart());
        assertEquals(caret, editor.getSelectionEnd());
        assertEquals(MID, BaseInputConnection.getComposingSpanStart(editor.getText()));
        assertEquals(
            MID + 5, BaseInputConnection.getComposingSpanEnd(editor.getText()));
        ime.finishComposingText();
        assertTrue(ime.setSelection(MID + 4, MID + 1));
        overlayFrame(overlays(draft, "", PANEL), revision());
        assertEquals(MID + 4, editor.getSelectionStart());
        assertEquals(MID + 1, editor.getSelectionEnd());
        ime.commitText("X", 1);
        assertEquals(draft.substring(0, MID + 1) + "X" + draft.substring(MID + 4),
            editor.getText().toString());
    }

    @Test
    public void overlayCacheRetainsOnlyGeometryAndSkipsEmptyFrames() {
        Object layer = getField(host, "editorLayer");
        String[] empty = getField(layer, "overlayLayout");
        assertEquals(0, empty.length);
        overlayFrame(overlays(PASTE, ""), revision());
        assertSame(empty, getField(layer, "overlayLayout"));
        overlayFrame(overlays(PASTE, "", PANEL), revision());
        String[] geometry = getField(layer, "overlayLayout");
        assertArrayEquals(new String[] {PANEL}, geometry);
        assertTrue(ime.commitText("new draft", 1));
        overlayFrame(overlays(editor.getText().toString(), "", PANEL), revision());
        assertSame(geometry, getField(layer, "overlayLayout"));
        overlayFrame(overlays(PASTE, ""), revision());
        String[] cleared = getField(layer, "overlayLayout");
        assertEquals(0, cleared.length);
        overlayFrame(overlays(PASTE, ""), revision());
        assertSame(cleared, getField(layer, "overlayLayout"));
    }

    @Test
    public void inlineEndConfirmationReceivesTouchesWhileTypingMovingAndResizing() {
        sceneReceiver();
        View scene = host.box.getChildAt(0);
        int[] ends = {0}, cancels = {0};
        // Breeze replaces the runner with an inline alertdialog inside the
        // persistent popover. The JNI scene receiver owns both its buttons.
        Rect end = new Rect(), cancel = new Rect();
        scene.setOnTouchListener((v, event) -> {
            delivered++;
            if (event.getActionMasked() == MotionEvent.ACTION_UP) {
                int x = (int) event.getX(), y = (int) event.getY();
                if (end.contains(x, y))
                    ends[0]++;
                if (cancel.contains(x, y))
                    cancels[0]++;
            }
            return true;
        });
        assertTrue(ime.setSelection(MID, MID));
        int stale = revision();
        assertTrue(ime.setComposingText("newest diary", 1));
        String draft = editor.getText().toString();
        int caret = editor.getSelectionEnd();
        // Initial confirmation, dragged confirmation, resized confirmation.
        for (Rect panel : new Rect[] {new Rect(40, 40, 160, 140),
                 new Rect(210, 40, 330, 140), new Rect(180, 20, 350, 170)}) {
            String geometry = panel.left + "," + panel.top + "," + panel.width() + ","
                + panel.height() + ",0,0,0,0,0,0,0,0,1,0,0,0,1,0";
            end.set(panel.left + 10, panel.bottom - 35, panel.right - 10,
                panel.bottom - 10);
            cancel.set(
                panel.left + 10, panel.top + 10, panel.right - 10, panel.top + 35);
            overlayFrame(overlays(PASTE, "", geometry), stale);
            assertEquals(Color.GREEN, pixel(end.centerX(), end.centerY()));
            assertEquals(Color.GREEN, pixel(cancel.centerX(), cancel.centerY()));
            int before = ends[0];
            tap(end.centerX(), end.centerY());
            assertEquals(before + 1, ends[0]);
            before = cancels[0];
            tap(cancel.centerX(), cancel.centerY());
            assertEquals(before + 1, cancels[0]);
            assertEquals(draft, editor.getText().toString());
            assertEquals(caret, editor.getSelectionEnd());
            assertEquals(
                MID, BaseInputConnection.getComposingSpanStart(editor.getText()));
        }
        // The old location and dismissed confirmation return to EditText.
        assertEquals(Color.RED, pixel(100, 100));
        int before = delivered;
        tap(100, 100);
        assertEquals(before, delivered);
        overlayFrame(overlays(draft, ""), revision());
        assertEquals(Color.RED, pixel(end.centerX(), end.centerY()));
        tap(end.centerX(), end.centerY());
        assertEquals(before, delivered);
        assertEquals(3, ends[0]);
        assertEquals(3, cancels[0]);
    }

    @Test
    public void playerDragRetainsTouchOwnershipAcrossMovedAndResizedCutouts() {
        sceneReceiver();
        overlayFrame(overlays(PASTE, "", PANEL), revision());
        assertTrue(ime.setSelection(MID, MID));
        assertTrue(ime.setComposingText("draft", 1));
        String draft = editor.getText().toString();
        int caret = editor.getSelectionEnd();
        touch(MotionEvent.ACTION_DOWN, 100, 90);
        assertEquals(1, delivered);
        String moved = PANEL.replace("1,0,0,0,1,0", "1,0,170,0,1,0");
        overlayFrame(overlays(draft, "", moved), revision());
        // Composing glyphs/selection can cover the editor's red background.
        assertNotEquals(Color.GREEN, pixel(100, 90));
        assertEquals(Color.GREEN, pixel(270, 90));
        touch(MotionEvent.ACTION_MOVE, 270, 90);
        overlayFrame(
            overlays(draft, "", moved.replace("120,100", "150,120")), revision());
        assertEquals(Color.GREEN, pixel(340, 90));
        // Still deliver UP to the original scene target, even outside the
        // latest cutout. EditText must not adopt the middle of a scene drag.
        touch(MotionEvent.ACTION_UP, 100, 90);
        assertEquals(3, delivered);
        assertEquals(draft, editor.getText().toString());
        assertEquals(caret, editor.getSelectionEnd());
    }

    // Control runtime delivery independently from the framework input connection.
    // Only the JNI boundary and its dispatcher are replaced.
    @Implements(value = CheckedRuntime.class, isInAndroidSdk = false)
    public static class Queue {
        @Implementation
        protected static void __staticInitializer__() {
        }
        static long sequence;
        static int calls;
        static boolean delayed;
        static final ArrayDeque<Runnable> pending = new ArrayDeque<>();
        @Implementation
        protected static long posted() {
            return sequence;
        }
        @Implementation
        protected static long post(Runnable task) {
            if (delayed)
                pending.add(task);
            else
                task.run();
            return ++sequence;
        }
        static void drain() {
            while (!pending.isEmpty())
                pending.remove().run();
        }
        @Implementation
        protected static <T> T call(Callable<T> task) throws Exception {
            calls++;
            drain();
            return task.call();
        }
    }

    @Implements(value = ZxActivity.class, isInAndroidSdk = false)
    public static class Bridge extends ShadowActivity {
        static int anchor, caret, scroll, backspaces;
        @Implementation
        protected void runtimeEditorScroll(int dy) {
            scroll += dy;
        }
        static boolean deferred;
        static String value;
        static String[] nextField;
        static ParagraphBackspaceTest.Document document;
        @Implementation
        protected boolean runtimeKey(
            int key, String text, int modifiers, boolean editing) {
            if (editing && key == 0xff08)
                backspaces++;
            if (editing && document != null)
                return document.key(key);
            return editing
                && (key == KeyInput.ENTER || (key == 0xff08 && nextField != null));
        }
        static final ArrayList<String> edits = new ArrayList<>();
        @Implementation
        protected String[] runtimeInput() {
            return document == null ? nextField : document.input();
        }
        @Implementation
        protected boolean runtimeText(String text, int start, int end) {
            edits.add(text);
            value = text;
            runtimeSelection(start, end);
            if (document != null)
                document.edit();
            return deferred;
        }
        @Implementation
        protected void runtimeSelection(int start, int end) {
            anchor = start;
            caret = end;
        }
    }

    public static class Host extends ZxActivity {
        FrameLayout box;
        @Override
        void openProgram(Bundle state) {
            box = new FrameLayout(this);
            setContentView(box);
            setField(this, "root", box);
            Class<?> scene = Arrays.stream(ZxActivity.class.getDeclaredClasses())
                                 .filter(c -> c.getSimpleName().equals("SceneView"))
                                 .findFirst()
                                 .orElseThrow();
            setField(this, "view",
                callConstructor(scene, ClassParameter.from(ZxActivity.class, this)));
            setField(this, "started", true);
        }
    }

    private int revision() {
        return getField(host, "textRevision");
    }

    // runtimeInput's 41 fields, with a 320px multiline block inside a shorter scroll
    // port.
    private void frame(
        String id, String text, int token, int caret, int revision, int clipTop) {
        frame(id, text, token, caret, revision, clipTop, 0, 180);
    }

    private void frame(String id, String text, int token, int caret, int revision,
        int clipTop, int y, int height) {
        String[] in = field(id, text, token, caret, clipTop, y, height);
        callInstanceMethod(host, "applyEditor", ClassParameter.from(String[].class, in),
            ClassParameter.from(int.class, revision));
        editor = getField(host, "editor");
    }

    private String[] field(
        String id, String text, int token, int caret, int clipTop, int y, int height) {
        String[] in = new String[41];
        Arrays.fill(in, "0");
        in[0] = id;
        in[1] = text;
        in[2] = "text";
        in[3] = in[12] = in[13] = in[39] = in[40] = "";
        in[6] = in[28] = "360";
        in[7] = "320";
        in[10] = "-1";
        in[11] = "1";
        in[17] = "15";
        in[25] = "26";
        in[27] = Integer.toString(clipTop);
        in[5] = Integer.toString(y);
        in[29] = Integer.toString(height);
        in[33] = Integer.toString(token);
        in[34] = "-1";
        in[36] = in[37] = Integer.toString(caret);
        return in;
    }

    private void layout() {
        host.box.measure(MeasureSpec.makeMeasureSpec(390, MeasureSpec.EXACTLY),
            MeasureSpec.makeMeasureSpec(400, MeasureSpec.EXACTLY));
        host.box.layout(0, 0, 390, 400);
        editor.getViewTreeObserver().dispatchOnPreDraw();
    }

    private void visible(String step) {
        layout();
        Layout l = editor.getLayout();
        int line = l.getLineForOffset(editor.getSelectionEnd());
        int base = editor.getExtendedPaddingTop() - editor.getScrollY();
        int top = l.getLineTop(line) + base, bottom = l.getLineBottom(line) + base;
        Rect clip = editor.getClipBounds();
        System.out.printf("%s offset=%d line=%d scroll=%d row=[%d,%d) clip=[%d,%d)%n",
            step, editor.getSelectionEnd(), line, editor.getScrollY(), top, bottom,
            clip.top, clip.bottom);
        assertTrue(step, top >= clip.top && bottom <= clip.bottom);
    }

    @Before
    public void paste() {
        Queue.delayed = false;
        Bridge.deferred = true;
        Bridge.scroll = Bridge.backspaces = 0;
        Bridge.document = null;
        Bridge.nextField = null;
        Bridge.edits.clear();
        host = Robolectric.buildActivity(Host.class).create().get();
        frame("diary-entry-text", "", 0, 0, 0, 0);
        layout();
        ime = editor.onCreateInputConnection(new EditorInfo());
        assertTrue(ime.commitText(PASTE, 1));
        assertEquals(PASTE, Bridge.value);
        layout();
    }

    private void layoutWindow() {
        android.view.View decor = host.getWindow().getDecorView();
        decor.measure(MeasureSpec.makeMeasureSpec(390, MeasureSpec.EXACTLY),
            MeasureSpec.makeMeasureSpec(400, MeasureSpec.EXACTLY));
        decor.layout(0, 0, 390, 400);
    }

    @Test
    public void onlyDeferredEditsSkipImmediateCaptureAndLayout() {
        Object view = getField(host, "view");
        Object frames = getField(view, "frames");
        setField(frames, "dirty", false);
        setField(frames, "sync", false);
        assertTrue(ime.deleteSurroundingText(1, 0));
        assertFalse((boolean) getField(frames, "dirty"));
        assertFalse((boolean) getField(frames, "sync"));
        Bridge.deferred = false;
        assertTrue(ime.deleteSurroundingText(1, 0));
        assertTrue((boolean) getField(frames, "dirty"));
        assertTrue((boolean) getField(frames, "sync"));
        Bridge.deferred = true;
        assertTrue(ime.deleteSurroundingText(1, 0));
        assertTrue((boolean) getField(frames, "dirty"));
        assertTrue((boolean) getField(frames, "sync"));
    }

    private void deleteBurst(boolean hardware) {
        layoutWindow();
        String tail = "abcdefghi\n".repeat(32);
        String prefix = PASTE.repeat(20);
        assertTrue(ime.commitText(prefix + tail, 1));
        Queue.delayed = true;
        Queue.calls = 0;
        Bridge.edits.clear();
        long start = System.nanoTime();
        for (int i = 0; i < tail.length(); i++) {
            if (hardware) {
                host.dispatchKeyEvent(
                    new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL));
                host.dispatchKeyEvent(
                    new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_DEL));
            } else {
                assertTrue(ime.deleteSurroundingText(1, 0));
            }
        }
        long elapsed = System.nanoTime() - start;
        // The queued deletes reuse the paste, even though it was delivered.
        Object post = getField(host, "textPost");
        assertSame(Bridge.value, getField(post, "value"));
        Queue.drain();
        System.out.printf(
            "sdk=%d hardware=%s chars=%d deletes=%d ms=%.2f waits=%d deliveries=%d%n",
            android.os.Build.VERSION.SDK_INT, hardware,
            PASTE.length() + prefix.length() + tail.length(), tail.length(),
            elapsed / 1e6, Queue.calls, Bridge.edits.size());
        assertEquals(0, Queue.calls);
        assertEquals(1, Bridge.edits.size());
        assertEquals((PASTE + prefix).length(), editor.length());
        assertEquals(PASTE + prefix, editor.getText().toString());
        assertEquals(PASTE + prefix, Bridge.value);
        assertEquals(editor.length(), Bridge.anchor);
        assertEquals(editor.length(), Bridge.caret);
    }

    private void joinAndContinue(boolean hardware) {
        layoutWindow();
        int old = revision();
        Queue.delayed = true;
        ime.setSelection(0, 0);
        Bridge.nextField = field("previous", "abc" + PASTE, 1, 3, 0, 0, 180);
        if (hardware)
            assertTrue(host.dispatchKeyEvent(
                new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL)));
        else
            assertTrue(ime.deleteSurroundingText(1, 0));
        assertEquals(3, editor.getSelectionStart());
        assertTrue(ime.deleteSurroundingTextInCodePoints(1, 0));
        frame("diary-entry-text", PASTE, 0, 0, old, 0);
        assertTrue(ime.commitText("!", 1));
        Queue.drain();
        assertEquals("ab!" + PASTE, Bridge.value);
        assertEquals(Bridge.value, editor.getText().toString());
        assertEquals(3, Bridge.caret);
    }

    @Test
    public void hardwareJoin() {
        joinAndContinue(true);
    }

    @Test
    public void surroundingJoin() {
        joinAndContinue(false);
    }

    private enum DeletePath { UTF16, CODE_POINTS, IME_KEY, HARDWARE }

    private void backspace(DeletePath path) {
        if (path == DeletePath.UTF16) {
            assertTrue(ime.deleteSurroundingText(1, 0));
        } else if (path == DeletePath.CODE_POINTS) {
            assertTrue(ime.deleteSurroundingTextInCodePoints(1, 0));
        } else {
            KeyEvent down = new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL);
            KeyEvent up = KeyEvent.changeAction(down, KeyEvent.ACTION_UP);
            if (path == DeletePath.IME_KEY) {
                assertTrue(ime.sendKeyEvent(down));
                ime.sendKeyEvent(up);
            } else {
                assertTrue(host.dispatchKeyEvent(down));
                host.dispatchKeyEvent(up);
            }
        }
    }

    private void consecutiveJoins(DeletePath path) {
        layoutWindow();
        Queue.delayed = true;
        ime.beginBatchEdit();
        assertTrue(ime.setComposingRegion(2, 5));
        assertTrue(ime.setSelection(0, 0));
        assertEquals(2, BaseInputConnection.getComposingSpanStart(editor.getText()));
        // Joining an empty predecessor can leave the same ID, text and tokens.
        Bridge.nextField = field("diary-entry-text", PASTE, 0, 0, 0, 0, 180);
        backspace(path);
        assertEquals(1, Bridge.backspaces);
        assertEquals(0, Bridge.caret);
        assertEquals(-1, BaseInputConnection.getComposingSpanStart(editor.getText()));
        Bridge.nextField = field("empty", PASTE, 0, 0, 0, 0, 180);
        backspace(path);
        assertEquals(0, editor.getSelectionStart());
        Bridge.nextField = field("previous", "ab" + PASTE, 0, 2, 0, 0, 180);
        backspace(path);
        assertEquals(2, editor.getSelectionStart());
        backspace(path);
        ime.endBatchEdit();
        Queue.drain();
        assertEquals(3, Bridge.backspaces);
        assertEquals("a" + PASTE, Bridge.value);
        assertEquals(1, Bridge.caret);
    }

    @Test
    public void consecutiveSurroundingJoins() {
        consecutiveJoins(DeletePath.UTF16);
    }

    @Test
    public void consecutiveCodePointJoins() {
        consecutiveJoins(DeletePath.CODE_POINTS);
    }

    @Test
    public void consecutiveImeKeyJoins() {
        consecutiveJoins(DeletePath.IME_KEY);
    }

    @Test
    public void consecutiveHardwareJoins() {
        consecutiveJoins(DeletePath.HARDWARE);
    }

    @Test
    public void mixedDeletesThroughEmptyFields() {
        layoutWindow();
        Queue.delayed = true;
        ime.beginBatchEdit();
        ime.setSelection(0, PASTE.length());
        assertTrue(ime.commitText("", 1));
        Bridge.nextField = field("empty", "", 0, 0, 0, 0, 180);
        backspace(DeletePath.IME_KEY);
        assertEquals("", Bridge.value);
        assertEquals("empty", getField(host, "focused"));
        Bridge.nextField = field("previous", "ab", 0, 2, 0, 0, 180);
        backspace(DeletePath.CODE_POINTS);
        backspace(DeletePath.HARDWARE);
        backspace(DeletePath.UTF16);
        ime.endBatchEdit();
        Queue.drain();
        assertEquals(2, Bridge.backspaces);
        assertEquals("", editor.getText().toString());
        assertEquals("", Bridge.value);
        assertEquals(0, Bridge.caret);
    }

    @Test
    public void declinedJoinKeepsComposition() {
        assertTrue(ime.setComposingRegion(0, 4));
        assertTrue(ime.setSelection(0, 0));
        assertTrue(ime.deleteSurroundingText(1, 0));
        assertEquals(1, Bridge.backspaces);
        assertEquals(0, BaseInputConnection.getComposingSpanStart(editor.getText()));
        assertEquals(4, BaseInputConnection.getComposingSpanEnd(editor.getText()));
        assertEquals(PASTE, editor.getText().toString());
    }

    @Test
    public void deleteAroundCompositionAndSelection() {
        layoutWindow();
        Queue.delayed = true;
        ime.setSelection(MID, MID);
        ime.setComposingText("xyz", 1);
        ime.deleteSurroundingText(1, 0);
        ime.deleteSurroundingText(1, 0);
        assertEquals(
            MID - 2, BaseInputConnection.getComposingSpanStart(editor.getText()));
        assertEquals(
            MID + 1, BaseInputConnection.getComposingSpanEnd(editor.getText()));
        ime.finishComposingText();
        ime.setSelection(MID + 1, MID - 2);
        host.dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL));
        Queue.drain();
        assertEquals(PASTE.substring(0, MID - 2) + PASTE.substring(MID), Bridge.value);
        assertEquals(MID - 2, Bridge.anchor);
        assertEquals(Bridge.anchor, Bridge.caret);
    }

    @Test
    public void batchFlushKeepsMixedEditsAndFinalSelection() {
        Queue.delayed = true;
        ime.beginBatchEdit();
        ime.setSelection(MID, MID);
        ime.commitText("abc", 1);
        ime.deleteSurroundingText(1, 0);
        ime.deleteSurroundingText(1, 0);
        ime.setSelection(8, 4);
        callInstanceMethod(host, "flushEditor");
        Queue.drain();
        assertEquals(
            PASTE.substring(0, MID) + "a" + PASTE.substring(MID), Bridge.value);
        assertEquals(8, Bridge.anchor);
        assertEquals(4, Bridge.caret);
        ime.endBatchEdit();
        assertTrue(Queue.pending.isEmpty());
    }

    @Test
    public void runtimeCanTakeSnapshotsBetweenDeletes() {
        Queue.delayed = true;
        ime.setSelection(MID, MID);
        for (int i = 1; i <= 4; i++) {
            assertTrue(ime.deleteSurroundingText(1, 0));
            if (i % 2 == 0) {
                Queue.drain();
                assertEquals(
                    PASTE.substring(0, MID - i) + PASTE.substring(MID), Bridge.value);
                assertEquals(MID - i, Bridge.caret);
            }
        }
    }

    @Test
    public void surroundingBurst() {
        deleteBurst(false);
    }

    @Test
    public void hardwareBurst() {
        deleteBurst(true);
    }

    @Test
    public void sameLengthReplacementAndFieldSwitchDiscardSnapshot() {
        String replacement = "z".repeat(PASTE.length());
        frame("diary-entry-text", replacement, 1, MID, revision(), 0);
        assertNull(getField(host, "textPost"));
        assertTrue(ime.deleteSurroundingText(1, 0));
        assertEquals(replacement.substring(1), Bridge.value);
        frame("another-field", Bridge.value, 2, MID, revision(), 0);
        assertNull(getField(host, "textPost"));
        assertTrue(ime.deleteSurroundingText(1, 0));
        assertEquals(replacement.substring(2), Bridge.value);
    }

    @Test
    public void queuedObserverSeesIntermediateDelete() {
        Queue.delayed = true;
        ime.setSelection(MID, MID);
        assertTrue(ime.deleteSurroundingText(1, 0));
        CheckedRuntime.post(() -> {
            assertEquals(
                PASTE.substring(0, MID - 1) + PASTE.substring(MID), Bridge.value);
            assertEquals(MID - 1, Bridge.caret);
        });
        assertTrue(ime.deleteSurroundingText(1, 0));
        Queue.drain();
        assertEquals(PASTE.substring(0, MID - 2) + PASTE.substring(MID), Bridge.value);
        assertEquals(MID - 2, Bridge.caret);
    }

    // Simulate the runtime taking every edit between key events. Exclude queue
    // delivery from the UI timings and check each delivered caret and length.
    private void pacedDeletes(boolean hardware) {
        layoutWindow();
        Queue.delayed = true;
        String line = "abcdefghij".repeat(9) + "\n";
        for (int length : new int[] {10000, 100000, 1000000}) {
            String text = line.repeat(length / line.length())
                + "x".repeat(length % line.length());
            ime.setSelection(0, editor.length());
            assertTrue(ime.commitText(text, 1));
            Queue.drain();
            Queue.calls = 0;
            long[] times = new long[100];
            int copies = 0;
            String previous = getField(getField(host, "textPost"), "value");
            for (int i = 0; i < times.length; i++) {
                Bridge.edits.clear();
                long start = System.nanoTime();
                if (hardware) {
                    host.dispatchKeyEvent(
                        new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL));
                    host.dispatchKeyEvent(
                        new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_DEL));
                } else {
                    assertTrue(ime.deleteSurroundingText(1, 0));
                }
                times[i] = System.nanoTime() - start;
                String snapshot = getField(getField(host, "textPost"), "value");
                if (snapshot != previous)
                    copies++;
                previous = snapshot;
                Queue.drain();
                assertEquals(length - i - 1, Bridge.value.length());
                assertEquals(Bridge.value.length(), Bridge.caret);
            }
            Arrays.sort(times);
            System.out.printf(
                "paced sdk=%d hardware=%s chars=%d copies=%d us p50=%d p95=%d max=%d%n",
                android.os.Build.VERSION.SDK_INT, hardware, length, copies,
                times[49] / 1000, times[94] / 1000, times[99] / 1000);
            assertEquals(0, copies);
            assertEquals(0, Queue.calls);
            assertEquals(text.substring(0, length - times.length), Bridge.value);
        }
    }

    @Test
    public void pacedHardware() {
        pacedDeletes(true);
    }

    @Test
    public void pacedSurrounding() {
        pacedDeletes(false);
    }

    @Test
    public void enterAtBottomOfClip() {
        ime.setSelection(MID, MID);
        layout();
        Layout l = editor.getLayout();
        int line = l.getLineForOffset(MID);
        editor.scrollTo(0, l.getLineBottom(line) - editor.getClipBounds().bottom);
        visible("before Enter");
        int scroll = editor.getScrollY();
        assertTrue(ime.commitText("\n", 1));
        assertEquals(
            PASTE.substring(0, MID) + "\n" + PASTE.substring(MID), Bridge.value);
        assertEquals(MID + 1, Bridge.anchor);
        assertEquals(MID + 1, Bridge.caret);
        visible("after Enter");
        assertEquals(26, editor.getScrollY() - scroll);
        // RichEditor splits on Enter and requests the start of the next block.
        frame("diary-entry-text-block-1", PASTE.substring(MID), 1, 0, revision(), 140);
        assertEquals(0, editor.getSelectionEnd());
        layout();
        assertEquals(0, editor.getScrollY()); // Parent owns the hidden first line.
        frame("diary-entry-text-block-1", PASTE.substring(MID), 1, 0, revision(), 0);
        visible("restored block");
        assertEquals(0, editor.getScrollY());
    }

    @Test
    public void firstLineStaysAtScrollPortBottomAfterSplit() {
        ime.setSelection(MID, MID);
        ime.commitText("\n", 1);
        // ZX has revealed the first 26px row at the bottom of [171,384).
        for (int i = 0; i < 3; i++) {
            frame("diary-entry-text-block-1", PASTE.substring(MID), 1, 0, revision(), 0,
                358, 26);
            visible("nested reveal");
            assertEquals(358, editor.getTop());
            assertEquals(0, editor.getScrollY());
            assertEquals(0, editor.getSelectionEnd());
        }
    }

    @Test
    public void middleCorrectionSurvivesControlledEchoAndLayout() {
        frame("diary-entry-text", PASTE, 0, PASTE.length(), revision(), 0);
        int beforeTap = revision();
        assertTrue(ime.setSelection(MID - 1, MID));
        // A frame captured before the tap must not restore the end position.
        frame("diary-entry-text", PASTE, 1, PASTE.length(), beforeTap, 0);
        assertEquals(MID - 1, editor.getSelectionStart());
        assertEquals(MID, editor.getSelectionEnd());
        assertTrue(ime.commitText("x", 1));
        String corrected = PASTE.substring(0, MID - 1) + "x" + PASTE.substring(MID);
        android.text.Editable sameText = editor.getText();
        int deliveries = Bridge.edits.size();
        for (int i = 0; i < 3; i++) {
            frame("diary-entry-text", corrected, 0, MID, revision(), i);
            layout();
            assertSame("equal echoes retain IME text", sameText, editor.getText());
            assertEquals(MID, editor.getSelectionStart());
            assertEquals(MID, editor.getSelectionEnd());
        }
        assertEquals(deliveries, Bridge.edits.size());
        assertTrue(ime.setSelection(MID, MID));
        assertTrue(ime.commitText("y", 1));
        assertEquals(corrected.substring(0, MID) + "y" + corrected.substring(MID),
            editor.getText().toString());
        assertEquals(MID + 1, editor.getSelectionEnd());
    }

    @Test
    public void programmaticTextUpdateKeepsMiddleSelection() {
        frame("diary-entry-text", PASTE, 0, PASTE.length(), revision(), 0);
        assertTrue(ime.setSelection(MID - 2, MID));
        int deliveries = Bridge.edits.size();
        String updated = PASTE + "external update";
        frame("diary-entry-text", updated, 0, MID, revision(), 0);
        assertEquals(updated, editor.getText().toString());
        assertEquals(MID - 2, editor.getSelectionStart());
        assertEquals(MID, editor.getSelectionEnd());
        assertEquals(deliveries, Bridge.edits.size());
    }

    @Test
    public void delayedCaretFrameDuringComposition() {
        int pasted = revision();
        ime.setSelection(MID, MID);
        ime.setComposingRegion(MID - 2, MID);
        frame("diary-entry-text", PASTE, 1, PASTE.length(), pasted, 0);
        assertEquals(MID, editor.getSelectionEnd());
        assertTrue(revision() > pasted);
        frame("diary-entry-text", PASTE, 1, MID, revision(), 0);
        assertEquals(
            MID - 2, BaseInputConnection.getComposingSpanStart(editor.getText()));
        assertEquals(MID, BaseInputConnection.getComposingSpanEnd(editor.getText()));
        ime.finishComposingText();
        ime.commitText("\n", 1);
        assertEquals(MID + 1, Bridge.caret);
        assertEquals('\n', Bridge.value.charAt(MID));
    }

    @Test
    public void panDoesNotRevealAnUnchangedCaret() {
        ime.setSelection(MID, MID);
        layout();
        Layout l = editor.getLayout();
        int y = l.getLineTop(l.getLineForOffset(MID)) - 210;
        editor.scrollTo(0, y);
        for (int i = 0; i < 3; i++) {
            frame("diary-entry-text", PASTE, 0, MID, revision(), i * 5);
            layout();
            editor.onPreDraw();
            assertEquals(MID, editor.getSelectionEnd());
            assertEquals(y, editor.getScrollY());
        }
    }

    private void contentFrame(
        String id, String text, int token, int caret, int clipTop) {
        String[] in = field(id, text, token, caret, clipTop, 0, 180);
        in[7] = "4800";
        callInstanceMethod(host, "applyEditor", ClassParameter.from(String[].class, in),
            ClassParameter.from(int.class, revision()));
        layout();
    }

    @Test
    public void explicitCaretAfterMiddleSplitAndJoinRevealsThroughParent() {
        ime.setSelection(MID, MID);
        Bridge.nextField = field("tail", PASTE.substring(MID), 1, 0, 0, 0, 180);
        assertTrue(ime.commitText("\n", 1));
        assertEquals(0, editor.getSelectionEnd());
        Bridge.nextField = field("diary-entry-text", PASTE, 2, MID, 0, 0, 180);
        assertTrue(ime.deleteSurroundingText(1, 0));
        assertEquals(PASTE, editor.getText().toString());
        assertEquals(MID, editor.getSelectionEnd());
        contentFrame("diary-entry-text", PASTE, 2, MID, 2200);
        assertEquals(0, editor.getScrollY());
        Bridge.scroll = 0;
        assertTrue(ime.setSelection(PASTE.length(), PASTE.length()));
        layout();
        int down = Bridge.scroll;
        assertTrue("explicit caret needs parent reveal", down > 0);
        for (int i = 0; i < 3; i++) {
            editor.onPreDraw();
            assertEquals(
                "one request while awaiting the parent frame", down, Bridge.scroll);
        }
        contentFrame("diary-entry-text", PASTE, 2, PASTE.length(), 2200 + down);
        visible("end after middle split/join");
        assertEquals(0, editor.getScrollY());
        Bridge.scroll = 0;
        assertTrue(ime.setSelection(0, 0));
        layout();
        int up = Bridge.scroll;
        assertTrue("caret at start needs upward reveal", up < 0);
        contentFrame("diary-entry-text", PASTE, 2, 0, 2200 + down + up);
        visible("start after middle split/join");
        assertEquals(0, editor.getScrollY());
    }

    @Test
    public void parentPanAndRepeatedSelectionDoNotRevealUnchangedCaret() {
        ime.setSelection(MID, MID);
        contentFrame("diary-entry-text", PASTE, 1, MID, 2200);
        Bridge.scroll = 0;
        for (int i = 0; i < 3; i++) {
            contentFrame("diary-entry-text", PASTE, 1, MID, 2800 + i * 5);
            assertTrue(ime.setSelection(MID, MID));
            editor.onPreDraw();
            assertEquals(0, Bridge.scroll);
            assertEquals(0, editor.getScrollY());
        }
    }

    @Test
    public void explicitCaretParentRevealConvertsFractionalDensity() {
        setField(host, "scale", 1.75f);
        explicitCaretAfterMiddleSplitAndJoinRevealsThroughParent();
    }

    @Test
    public void pasteEndIsVisible() {
        visible("paste");
    }

    @Test
    public void typingAndSpaceAtSoftWrap() {
        String words = "the quiet morning over the hills ".repeat(55);
        ime.setSelection(0, editor.length());
        ime.commitText(words, 1);
        layout();
        int at = editor.getLayout().getLineEnd(19) - 1;
        ime.setSelection(at, at);
        layout();
        int line = editor.getLayout().getLineForOffset(at);
        editor.scrollTo(0, editor.getLayout().getLineBottom(line) - 180);
        String expected = words;
        for (String key :
            new String[] {" ", "t", "h", "e", " ", "n", "e", "w", " ", "\n"}) {
            int before = editor.getLayout().getLineForOffset(at);
            int scroll = editor.getScrollY();
            expected = expected.substring(0, at) + key + expected.substring(at);
            ime.commitText(key, 1);
            at++;
            assertEquals(expected, Bridge.value);
            assertEquals(at, Bridge.caret);
            visible(key.equals(" ") ? "Space" : key.equals("\n") ? "Enter" : key);
            assertTrue(Math.abs(editor.getLayout().getLineForOffset(at) - before) <= 1);
            assertTrue(Math.abs(editor.getScrollY() - scroll) <= 26);
        }
    }

    private void rapidSplit(boolean delayed) {
        ime.setSelection(MID, MID);
        String prefix = PASTE.substring(0, MID), tail = PASTE.substring(MID);
        Bridge.nextField = field("diary-entry-text-block-1", tail, 1, 0, 0, 358, 26);
        Bridge.edits.clear();
        Queue.delayed = delayed;
        ime.commitText("x", 1);
        ime.commitText("\n", 1);
        ime.commitText(" ", 1);
        ime.commitText("a", 1);
        Queue.drain();
        System.out.printf("delayed=%s posted lengths=%s caret=%d%n", delayed,
            Bridge.edits.stream().map(String::length).toList(), Bridge.caret);
        assertTrue(Bridge.edits.contains(prefix + "x\n" + tail));
        assertEquals(" a" + tail, Bridge.value);
        assertEquals(2, Bridge.caret);
        assertEquals(Bridge.value, editor.getText().toString());
    }
    @Test
    public void typingBeforeSplitFrame() {
        rapidSplit(false);
    }
    @Test
    public void typingBeforeRuntimeDrains() {
        rapidSplit(true);
    }

    @Test
    public void handledEnterAndImmediateSpace() {
        ime.setSelection(MID, MID);
        int old = revision();
        Bridge.nextField =
            field("diary-entry-text-block-1", PASTE.substring(MID), 1, 0, 0, 358, 26);
        assertTrue(host.dispatchKeyEvent(
            new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ENTER)));
        frame("diary-entry-text", PASTE, 0, MID, old, 0);
        ime.commitText(" ", 1);
        assertEquals(1, Bridge.caret);
        assertEquals(" " + PASTE.substring(MID), Bridge.value);
    }

    @Test
    public void trailingSpaceAtMeasuredWidth() {
        String text = "the quiet morning over the hills and into the evening";
        int width = host.measure(text, 15, 0, 0);
        String[] f = field("diary-entry-text", text, 1, text.length(), 0, 0, 180);
        f[6] = f[28] = Integer.toString(width);
        callInstanceMethod(host, "applyEditor", ClassParameter.from(String[].class, f),
            ClassParameter.from(int.class, revision()));
        layout();
        int before = editor.getLayout().getLineCount();
        assertEquals(1, before);
        assertTrue(host.measure(text + " ", 15, 0, 0) > width);
        ime.commitText(" ", 1);
        layout();
        System.out.printf(
            "trailing Space measured width=%d withSpace=%d lines=%d -> %d caret=%d%n",
            width, host.measure(text + " ", 15, 0, 0), before,
            editor.getLayout().getLineCount(), editor.getSelectionEnd());
        assertEquals(text + " ", Bridge.value);
        assertEquals(text.length() + 1, editor.getSelectionEnd());
        assertEquals(before, editor.getLayout().getLineCount());
    }

    private void finger(int action, float y, int ms) {
        MotionEvent event = MotionEvent.obtain(100, 100 + ms, action, 100, y, 0);
        event.setSource(android.view.InputDevice.SOURCE_TOUCHSCREEN);
        try {
            assertTrue(host.box.dispatchTouchEvent(event));
        } finally {
            event.recycle();
        }
    }

    @Test
    public void contentSizedFieldHandsSwipeToClippedParent() {
        // All lines fit the field. Only 180px of it fit above the IME.
        String[] in = field("diary-entry-text", PASTE, 1, MID, 0, 0, 180);
        in[7] = "4800";
        callInstanceMethod(host, "applyEditor", ClassParameter.from(String[].class, in),
            ClassParameter.from(int.class, revision()));
        layout();
        assertEquals("parent owns the offset", 0, editor.getScrollY());
        assertFalse(editor.canScrollVertically(1));
        finger(MotionEvent.ACTION_DOWN, 150, 0);
        finger(MotionEvent.ACTION_MOVE, 90, 20);
        int first = Bridge.scroll;
        assertTrue("clipped editor swallowed drag", first > 0);
        for (int i = 1; i <= 40; ++i)
            finger(MotionEvent.ACTION_MOVE, 90 - i * 0.25f, 20 + i);
        finger(MotionEvent.ACTION_UP, 80, 70);
        assertEquals(10, Bridge.scroll - first);
        assertEquals(MID, editor.getSelectionEnd());
        assertEquals(PASTE, editor.getText().toString());
        assertTrue(editor.isFocused());
        finger(MotionEvent.ACTION_DOWN, 50, 0);
        finger(MotionEvent.ACTION_MOVE, 120, 20);
        finger(MotionEvent.ACTION_CANCEL, 120, 30);
        assertTrue(Bridge.scroll < first);
    }

    @Test
    public void fieldScrollsInternallyBeforeParent() {
        editor.scrollTo(0, 400);
        assertTrue(editor.canScrollVertically(1));
        finger(MotionEvent.ACTION_DOWN, 150, 0);
        finger(MotionEvent.ACTION_MOVE, 90, 20);
        finger(MotionEvent.ACTION_MOVE, 50, 40);
        finger(MotionEvent.ACTION_UP, 50, 60);
        assertTrue(editor.getScrollY() > 400);
        assertEquals(0, Bridge.scroll);
    }

    @Test
    public void internalEdgeHandsOffDuringSameSwipe() {
        editor.scrollTo(0, editor.getLayout().getHeight() - editor.getHeight() - 12);
        finger(MotionEvent.ACTION_DOWN, 150, 0);
        finger(MotionEvent.ACTION_MOVE, 100, 20);
        assertEquals(0, Bridge.scroll);
        assertFalse(editor.canScrollVertically(1));
        finger(MotionEvent.ACTION_MOVE, 60, 40);
        finger(MotionEvent.ACTION_UP, 60, 50);
        assertEquals(40, Bridge.scroll);
        assertEquals(PASTE.length(), editor.getSelectionEnd());
    }

    @Test
    public void tapAfterDragStillPositionsCaret() {
        editor.scrollTo(0, 0);
        finger(MotionEvent.ACTION_DOWN, 60, 0);
        finger(MotionEvent.ACTION_MOVE, 120, 20);
        finger(MotionEvent.ACTION_UP, 120, 40);
        assertTrue(Bridge.scroll < 0);
        int offset = editor.getOffsetForPosition(100, 70);
        finger(MotionEvent.ACTION_DOWN, 70, 0);
        finger(MotionEvent.ACTION_UP, 70, 40);
        assertEquals(offset, editor.getSelectionEnd());
    }
}
