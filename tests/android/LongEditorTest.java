package com.ziran.app;

import static org.junit.Assert.*;
import static org.robolectric.util.ReflectionHelpers.*;

import android.graphics.Rect;
import android.os.Bundle;
import android.text.Layout;
import android.view.View.MeasureSpec;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.widget.EditText;
import android.widget.FrameLayout;
import java.util.Arrays;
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

    // Run posted edits synchronously and intercept only the JNI boundary. The
    // test delivers the corresponding scene frames independently of edits.
    @Implements(value = CheckedRuntime.class, isInAndroidSdk = false)
    public static class Queue {
        @Implementation
        protected static void __staticInitializer__() {
        }
        @Implementation
        protected static long post(Runnable task) {
            task.run();
            return 1;
        }
    }

    @Implements(value = ZxActivity.class, isInAndroidSdk = false)
    public static class Bridge extends ShadowActivity {
        static int anchor, caret;
        static String value;
        @Implementation
        protected void runtimeText(String text, int start, int end) {
            value = text;
            runtimeSelection(start, end);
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
        callInstanceMethod(host, "syncEditor", ClassParameter.from(String[].class, in),
            ClassParameter.from(int.class, revision));
        editor = getField(host, "editor");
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
        host = Robolectric.buildActivity(Host.class).create().get();
        frame("diary-entry-text", "", 0, 0, 0, 0);
        layout();
        ime = editor.onCreateInputConnection(new EditorInfo());
        assertTrue(ime.commitText(PASTE, 1));
        assertEquals(PASTE, Bridge.value);
        layout();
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

    @Test
    public void pasteEndIsVisible() {
        visible("paste");
    }
}
