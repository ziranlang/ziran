package com.ziran.app;

import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.graphics.Rect;
import android.os.Bundle;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/** The love host: the native game owns the full-screen GLES surface. */
public final class LoveActivity extends NativeActivity implements ResultHost {
    static {
        System.loadLibrary("ziran");
    }

    private static native void nativeText(byte[] utf8);
    private static native void nativeIncomingUrl(byte[] utf8);

    private static native void nativeVisibleArea(
        int left, int top, int right, int bottom);

    private static native void nativeInsets(int top, int bottom);

    private TextInput input;
    private StartPicture startPicture;
    private final Results results = new Results();

    public int registerResult(Result result) {
        return results.register(result);
    }

    public void removeResult(int id) {
        results.remove(id);
    }

    @Override
    protected void onActivityResult(int request, int code, Intent data) {
        if (!results.deliver(request, code, data)) {
            super.onActivityResult(request, code, data);
        }
    }

    /** Called from the game thread after its first frame. */
    public void firstPicture() {
        runOnUiThread(() -> startPicture.end());
    }

    @Override
    protected void onStop() {
        startPicture.stop();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        results.cancelAll(RESULT_CANCELED);
        super.onDestroy();
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        startPicture = new StartPicture(this);
        deliverIncomingUrl(getIntent());
        input = new TextInput(this);
        addContentView(input, new ViewGroup.LayoutParams(1, 1));
        final View root = getWindow().getDecorView();
        root.getViewTreeObserver().addOnGlobalLayoutListener(() -> {
            Rect visible = new Rect();
            int[] origin = new int[2];
            root.getWindowVisibleDisplayFrame(visible);
            root.getLocationOnScreen(origin);
            nativeVisibleArea(visible.left - origin[0], visible.top - origin[1],
                visible.right - origin[0], visible.bottom - origin[1]);
        });
        // The game draws between the status and navigation bars, whose own
        // pixels stay black behind the system's buttons.
        root.setOnApplyWindowInsetsListener((view, bars) -> {
            nativeInsets(bars.getSystemWindowInsetTop(), bars.getStableInsetBottom());
            return view.onApplyWindowInsets(bars);
        });
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        deliverIncomingUrl(intent);
    }

    private void deliverIncomingUrl(Intent intent) {
        if (intent != null && Intent.ACTION_VIEW.equals(intent.getAction())) {
            String url = intent.getDataString();
            if (url != null)
                nativeIncomingUrl(url.getBytes(StandardCharsets.UTF_8));
        }
    }

    /**
     * Called from the game thread with a LOVE_KEYBOARD number of love.h; 0 hides it.
     */
    public void showTextInput(final int kind) {
        runOnUiThread(() -> {
            InputMethodManager keyboard =
                (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
            if (kind != 0) {
                input.kind = kind;
                input.setFocusableInTouchMode(true);
                input.requestFocus();
                keyboard.restartInput(input);
                keyboard.showSoftInput(input, 0);
            } else {
                keyboard.hideSoftInputFromWindow(input.getWindowToken(), 0);
                input.setFocusable(false);
            }
        });
    }

    /** The clipboard's text as UTF-8, read on the UI thread; empty when it has none. */
    public byte[] clipboardText() {
        final String[] text = {""};
        final CountDownLatch done = new CountDownLatch(1);
        runOnUiThread(() -> {
            ClipboardManager clipboard =
                (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            ClipData clip = clipboard.getPrimaryClip();
            if (clip != null && clip.getItemCount() > 0) {
                CharSequence value = clip.getItemAt(0).coerceToText(this);
                text[0] = value == null ? "" : value.toString();
            }
            done.countDown();
        });
        try {
            done.await(1, TimeUnit.SECONDS);
        } catch (InterruptedException interrupted) {
            Thread.currentThread().interrupt();
        }
        return text[0].getBytes(StandardCharsets.UTF_8);
    }

    public void setClipboardText(byte[] utf8) {
        final String text = new String(utf8, StandardCharsets.UTF_8);
        runOnUiThread(() -> {
            ClipboardManager clipboard =
                (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            clipboard.setPrimaryClip(ClipData.newPlainText("text", text));
        });
    }

    private static void typed(CharSequence text) {
        if (text != null && text.length() > 0) {
            nativeText(text.toString().getBytes(StandardCharsets.UTF_8));
        }
    }

    /**
     * Receives the on-screen keyboard: committed text becomes love.textinput,
     * deletions and editor keys reach the game as key events.
     */
    private static final class TextInput extends View {
        // The number of the keyboard, from 1 on.
        private static final int[] TYPES = {
            // A keyboard that suggests no words.
            InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD,
            // Only digits, as for a PIN.
            InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_VARIATION_PASSWORD,
            InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL
                | InputType.TYPE_NUMBER_FLAG_SIGNED,
            InputType.TYPE_CLASS_PHONE,
            InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS,
            InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS,
        };
        private int kind = 1;

        TextInput(Context context) {
            super(context);
            // A dormant editor must not take the first D-pad key or open the IME on
            // launch.
            setFocusable(false);
        }

        @Override
        public boolean onCheckIsTextEditor() {
            return true;
        }

        @Override
        public InputConnection onCreateInputConnection(EditorInfo info) {
            info.inputType = TYPES[kind - 1];
            info.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI
                | EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_ACTION_DONE;
            return new BaseInputConnection(this, true) {
                @Override
                public boolean commitText(CharSequence text, int position) {
                    typed(text);
                    getEditable().clear();
                    return true;
                }

                @Override
                public boolean finishComposingText() {
                    typed(getEditable());
                    getEditable().clear();
                    return super.finishComposingText();
                }

                @Override
                public boolean deleteSurroundingText(int before, int after) {
                    for (int i = 0; i < before; i++) {
                        sendKeyEvent(
                            new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_DEL));
                        sendKeyEvent(
                            new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_DEL));
                    }
                    return true;
                }

                @Override
                public boolean sendKeyEvent(KeyEvent event) {
                    int character = event.getUnicodeChar();
                    if (character >= 32 && event.getAction() == KeyEvent.ACTION_DOWN) {
                        typed(new String(Character.toChars(character)));
                        return true;
                    }
                    if (character >= 32) {
                        return true;
                    }
                    return super.sendKeyEvent(event);
                }

                @Override
                public boolean performEditorAction(int action) {
                    sendKeyEvent(
                        new KeyEvent(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_ENTER));
                    sendKeyEvent(
                        new KeyEvent(KeyEvent.ACTION_UP, KeyEvent.KEYCODE_ENTER));
                    return true;
                }
            };
        }
    }
}
