package com.ziran.app;

import static org.junit.Assert.*;
import static org.robolectric.util.ReflectionHelpers.*;

import android.text.Layout;
import android.view.KeyEvent;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.widget.EditText;
import com.ziran.app.LongEditorTest.Bridge;
import com.ziran.app.LongEditorTest.Host;
import com.ziran.app.LongEditorTest.Queue;
import java.util.ArrayDeque;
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

    // Derive each JNI reply from the actual edit stream. Empty predecessors
    // disappear without changing the active field or its request tokens.
    static final class Document {
        final ArrayDeque<String> previous = new ArrayDeque<>();
        final String[] layout;
        int id;
        boolean reuseId;

        Document(String[] layout) {
            this.layout = layout;
        }

        String[] input() {
            String[] field = layout.clone();
            field[0] = "block-" + id;
            field[1] = Bridge.value;
            field[36] = Integer.toString(Bridge.anchor);
            field[37] = Integer.toString(Bridge.caret);
            return field;
        }

        void split(int start, int end) {
            previous.push(Bridge.value.substring(0, start));
            Bridge.value = Bridge.value.substring(end);
            Bridge.anchor = Bridge.caret = 0;
            if (!reuseId)
                id++;
        }

        void edit() {
            int newline = Bridge.value.indexOf('\n');
            if (newline >= 0)
                split(newline, newline + 1);
        }

        boolean key(int key) {
            if (key == KeyInput.ENTER) {
                split(Bridge.anchor, Bridge.caret);
                return true;
            }
            if (key != 0xff08 || Bridge.anchor != 0 || Bridge.caret != 0
                || previous.isEmpty())
                return false;
            String prefix = previous.pop();
            if (!prefix.isEmpty())
                id++;
            Bridge.value = prefix + Bridge.value;
            Bridge.anchor = Bridge.caret = prefix.length();
            return true;
        }
    }

    private void key(int code) {
        ime.sendKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN, code));
        ime.sendKeyEvent(new KeyEvent(KeyEvent.ACTION_UP, code));
    }

    @Test
    public void oldSelectionAfterFreshSplitCannotBlockGboardBackspace() {
        String original = "A pasted paragraph with a wrapped last line. ".repeat(36);
        ime.setSelection(0, editor.length());
        ime.commitText(original, 1);
        Document doc = new Document(getField(host, "editorLayout"));
        Bridge.document = doc;
        Queue.delayed = true;
        for (int cycle = 0; cycle < 3; cycle++) {
            for (int i = 1; i <= 16; i++) {
                int previousCaret = editor.getSelectionEnd() + 1;
                assertTrue(ime.commitText("\n", 1));
                assertEquals(i, doc.previous.size());
                caret(0);
                // Moto with Gboard sends the selection of the just-detached
                // Editable after the new paragraph has been bound to the view.
                callInstanceMethod(editor, "onSelectionChanged",
                    ClassParameter.from(int.class, previousCaret),
                    ClassParameter.from(int.class, previousCaret));
                Queue.drain();
                assertEquals(0, Bridge.anchor);
                assertEquals(0, Bridge.caret);
            }
            for (int i = 15; i >= 0; i--) {
                key(KeyEvent.KEYCODE_DEL);
                assertEquals(i, doc.previous.size());
                caret(i == 0 ? original.length() : 0);
            }
            assertEquals(original, editor.getText().toString());
            assertEquals(original, Bridge.value);
        }
        assertEquals(48, Bridge.backspaces);
    }

    @Test
    public void oldSelectionInsideTheNewParagraphIsAlsoStale() {
        ime.setSelection(0, editor.length());
        ime.commitText("a longer suffix", 1);
        ime.setSelection(1, 1);
        Document doc = new Document(getField(host, "editorLayout"));
        Bridge.document = doc;
        assertTrue(ime.commitText("\n", 1));
        caret(0);
        callInstanceMethod(editor, "onSelectionChanged", ClassParameter.from(int.class, 2),
            ClassParameter.from(int.class, 2));
        key(KeyEvent.KEYCODE_DEL);
        assertTrue(doc.previous.isEmpty());
        assertEquals("a longer suffix", editor.getText().toString());
        caret(1);
        assertTrue(ime.setSelection(2, 2));
        assertEquals(2, Bridge.caret);
    }

    // TextView.setText restarts the input method. On a Moto with Gboard a held
    // Backspace then stopped after one join, and every split reactivated the
    // keyboard. Paragraph changes must edit the field's Editable in place.
    @Test
    public void heldBackspaceJoinsEveryFreshBreakWithoutRestartingInput() {
        ime.setSelection(0, editor.length());
        ime.commitText("apple pear", 1);
        Document doc = new Document(getField(host, "editorLayout"));
        Bridge.document = doc;
        android.text.Editable text = editor.getText();
        for (int i = 1; i <= 5; i++) {
            key(KeyEvent.KEYCODE_ENTER);
            assertEquals(i, doc.previous.size());
            assertSame("split " + i + " replaced the Editable", text, editor.getText());
            caret(0);
        }
        // The keyboard repeats deleteSurroundingText on the same connection.
        for (int i = 4; i >= 0; i--) {
            assertTrue(ime.deleteSurroundingText(1, 0));
            assertEquals(i, doc.previous.size());
            assertSame("join " + i + " replaced the Editable", text, editor.getText());
            caret(i == 0 ? "apple pear".length() : 0);
        }
        Queue.drain();
        assertEquals("apple pear", editor.getText().toString());
        assertEquals("apple pear", Bridge.value);
    }

    private enum Enter { KEY, COMMIT, ACTION, BATCH, SAME_FIELD }

    private void cycles(Enter path) {
        ime.setSelection(0, editor.length());
        ime.commitText("aTail", 1);
        Document doc = new Document(getField(host, "editorLayout"));
        Bridge.document = doc;
        Queue.delayed = true;
        // First remove two blank lines successfully, then add more in the
        // middle of the same field, using the original InputConnection.
        for (int i = 0; i < 2; i++) {
            ime.commitText("\n", 1);
            ime.deleteSurroundingText(1, 0);
            assertTrue(doc.previous.isEmpty());
            assertEquals("aTail", editor.getText().toString());
            caret(5);
        }
        assertEquals(2, Bridge.backspaces);
        doc.reuseId = path == Enter.SAME_FIELD;
        ime.setSelection(1, 1);
        String prefix = "a";
        for (int i = 0; i < 12; i++) {
            String[] stale = doc.input();
            int revision = getField(host, "textRevision");
            ime.setComposingText("b", 1);
            ime.finishComposingText();
            prefix += "b";
            if (path == Enter.BATCH)
                doc.layout[35] = Integer.toString(i + 1);
            if (path == Enter.KEY)
                key(KeyEvent.KEYCODE_ENTER);
            else if (path == Enter.ACTION)
                ime.performEditorAction(i % 2 == 0 ? EditorInfo.IME_ACTION_NONE
                                                   : EditorInfo.IME_ACTION_UNSPECIFIED);
            else
                ime.commitText("\n", 1);
            assertEquals("split " + i, 1, doc.previous.size());
            assertEquals(prefix, doc.previous.peek());
            assertEquals("Tail", editor.getText().toString());
            caret(0);
            ime.beginBatchEdit();
            ime.commitText("\n", 1);
            if (android.os.Build.VERSION.SDK_INT >= 33)
                ime.commitText("\n", 1, null);
            else
                ime.commitText("\n", 1);
            ime.endBatchEdit();
            assertEquals(3, doc.previous.size());
            if (i == 5)
                assertNotNull(editor.onCreateInputConnection(new EditorInfo()));
            ime.commitText("x", 1);
            key(KeyEvent.KEYCODE_DEL);
            caret(0);
            assertEquals("Tail", editor.getText().toString());
            ime.setComposingRegion(0, 2);
            String focus = getField(host, "focused");
            ime.deleteSurroundingText(1, 0);
            assertEquals(focus, getField(host, "focused"));
            assertEquals("Tail", editor.getText().toString());
            assertEquals(
                -1, BaseInputConnection.getComposingSpanStart(editor.getText()));
            caret(0);
            key(KeyEvent.KEYCODE_DEL);
            ime.deleteSurroundingTextInCodePoints(1, 0);
            assertTrue(doc.previous.isEmpty());
            assertEquals(2 + (i + 1) * 3, Bridge.backspaces);
            caret(prefix.length());
            ime.commitText("c", 1);
            prefix += "c";
            callInstanceMethod(host, "applyEditor",
                ClassParameter.from(String[].class, stale),
                ClassParameter.from(int.class, revision));
            Queue.drain();
            assertEquals(prefix + "Tail", Bridge.value);
            assertEquals(Bridge.value, editor.getText().toString());
            assertEquals(doc.input()[0], getField(host, "focused"));
            caret(prefix.length());
            assertEquals(prefix.length(), Bridge.caret);
            assertEquals(Bridge.caret, Bridge.anchor);
        }
    }

    @Test
    public void repeatedImeEnterKeys() {
        cycles(Enter.KEY);
    }

    @Test
    public void repeatedCommittedNewlines() {
        cycles(Enter.COMMIT);
    }

    @Test
    public void repeatedSameFieldSplits() {
        cycles(Enter.SAME_FIELD);
    }

    @Test
    public void repeatedBatchSplits() {
        cycles(Enter.BATCH);
    }

    @Test
    public void repeatedMultilineEditorActions() {
        cycles(Enter.ACTION);
    }
}
