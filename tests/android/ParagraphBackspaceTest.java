package com.ziran.app;

import static org.junit.Assert.*;
import static org.robolectric.util.ReflectionHelpers.*;

import android.text.Layout;
import android.view.KeyEvent;
import android.view.inputmethod.InputConnection;
import android.widget.EditText;
import com.ziran.app.LongEditorTest.Bridge;
import com.ziran.app.LongEditorTest.Host;
import com.ziran.app.LongEditorTest.Queue;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.robolectric.RobolectricTestRunner;
import org.robolectric.annotation.Config;
import org.robolectric.annotation.GraphicsMode;

/**
 * Actual EditText layout and input, with controlled JNI replies for paragraph changes.
 */
@RunWith(RobolectricTestRunner.class)
@Config(
    sdk = {28, 34, 36}, manifest = Config.NONE, shadows = {Bridge.class, Queue.class})
@GraphicsMode(GraphicsMode.Mode.NATIVE)
public class ParagraphBackspaceTest {
    private final LongEditorTest fixture = new LongEditorTest();
    private Host host;
    private EditText editor;
    private InputConnection ime;

    @Before
    public void open() {
        fixture.paste();
        callInstanceMethod(fixture, "layoutWindow");
        host = getField(fixture, "host");
        editor = getField(fixture, "editor");
        ime = getField(fixture, "ime");
    }

    private void nextBlock(String id, String text, int caret) {
        String[] layout = getField(host, "editorLayout");
        Bridge.nextField = layout.clone();
        Bridge.nextField[0] = id;
        Bridge.nextField[1] = text;
        // Repeated joins can reuse the same request tokens. The returned
        // selection is the insertion point, including when it is zero.
        Bridge.nextField[36] = Bridge.nextField[37] = Integer.toString(caret);
    }

    private void caret(int expected) {
        assertEquals(expected, editor.getSelectionStart());
        assertEquals(expected, editor.getSelectionEnd());
    }

    private void deleteWrappedLines(String text, int stop) {
        callInstanceMethod(fixture, "layout");
        Layout layout = editor.getLayout();
        int line = layout.getLineForOffset(text.length() - 1);
        assertTrue(line > layout.getLineForOffset(stop));
        Object post = getField(host, "textPost");
        String snapshot = getField(post, "value");
        int calls = Queue.calls;
        int end = text.length();
        while (end > stop) {
            int start = Math.max(stop, layout.getLineStart(line--));
            assertTrue(start < end);
            for (int i = end; i > start; i--) {
                assertTrue(ime.deleteSurroundingText(1, 0));
                caret(i - 1);
                Object current = getField(host, "textPost");
                assertSame(snapshot, getField(current, "value"));
            }
            // Deliver one visual line at a time, leaving the next line queued
            // independently. A soft wrap must not trigger a paragraph join.
            Queue.drain();
            assertEquals(text.substring(0, start), Bridge.value);
            assertEquals(start, Bridge.anchor);
            assertEquals(start, Bridge.caret);
            assertEquals(calls, Queue.calls);
            end = start;
        }
    }

    @Test
    public void wrappedPasteEnterTwiceDeleteThroughBothBreaksAndType() {
        String paragraph = "a long wrapped sentence with spaces ".repeat(10);
        String prefix = (paragraph + "\n").repeat(160) + "last 🌅";
        assertTrue(ime.setSelection(0, editor.length()));
        assertTrue(ime.commitText(prefix + "\n" + paragraph, 1));
        Queue.delayed = true;
        deleteWrappedLines(prefix + "\n" + paragraph, prefix.length() + 1);
        assertTrue(ime.deleteSurroundingTextInCodePoints(1, 0));
        Queue.drain();
        assertEquals(prefix, Bridge.value);
        assertEquals(0, Bridge.backspaces);

        nextBlock("blank", "", 0);
        assertTrue(ime.commitText("\n", 1));
        caret(0);
        nextBlock("last", "", 0);
        assertTrue(host.dispatchKeyEvent(
            new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ENTER)));
        caret(0);
        assertTrue(ime.commitText(paragraph, 1));
        deleteWrappedLines(paragraph, 0);
        assertEquals("", Bridge.value);
        int stale = getField(host, "textRevision");
        String[] empty = Bridge.nextField;
        ime.beginBatchEdit();
        nextBlock("blank", "", 0);
        ime.sendKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL));
        ime.sendKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_DEL));
        assertEquals("blank", getField(host, "focused"));
        caret(0);
        nextBlock("diary-entry-text", prefix, prefix.length());
        assertTrue(ime.deleteSurroundingTextInCodePoints(1, 0));
        caret(prefix.length());
        assertTrue(ime.commitText("!", 1));
        ime.endBatchEdit();
        callInstanceMethod(host, "applyEditor",
            ClassParameter.from(String[].class, empty),
            ClassParameter.from(int.class, stale));
        caret(prefix.length() + 1);
        Queue.drain();
        assertEquals(2, Bridge.backspaces);
        assertEquals(prefix + "!", editor.getText().toString());
        assertEquals(prefix + "!", Bridge.value);
        assertEquals(prefix.length() + 1, Bridge.anchor);
        assertEquals(Bridge.anchor, Bridge.caret);
    }
}
