package com.ziran.app;

import android.view.KeyEvent;

/** Maps Android input to the optional UI host's shared key names and modifiers. */
final class KeyInput {
    static final int ENTER = 0xff0d;

    static int code(KeyEvent event) {
        switch (event.getKeyCode()) {
            case KeyEvent.KEYCODE_DEL:
                return 0xff08;
            case KeyEvent.KEYCODE_TAB:
                return 0xff09;
            case KeyEvent.KEYCODE_ENTER:
            case KeyEvent.KEYCODE_NUMPAD_ENTER:
            case KeyEvent.KEYCODE_DPAD_CENTER:
                return ENTER;
            case KeyEvent.KEYCODE_ESCAPE:
                return 0xff1b;
            case KeyEvent.KEYCODE_MOVE_HOME:
                return 0xff50;
            case KeyEvent.KEYCODE_DPAD_LEFT:
                return 0xff51;
            case KeyEvent.KEYCODE_DPAD_UP:
                return 0xff52;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                return 0xff53;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                return 0xff54;
            case KeyEvent.KEYCODE_PAGE_UP:
                return 0xff55;
            case KeyEvent.KEYCODE_PAGE_DOWN:
                return 0xff56;
            case KeyEvent.KEYCODE_MOVE_END:
                return 0xff57;
            case KeyEvent.KEYCODE_FORWARD_DEL:
                return 0xffff;
            default:
                int value = event.getUnicodeChar();
                return value > 0 && value <= 0x10ffff ? value : 0;
        }
    }
    static String text(KeyEvent event) {
        int value = event.getUnicodeChar();
        return value > 0 && value <= 0x10ffff ? new String(Character.toChars(value))
                                              : "";
    }
    static int modifiers(int state) {
        return ((state & KeyEvent.META_SHIFT_MASK) != 0 ? 1 : 0)
            | ((state & KeyEvent.META_CTRL_MASK) != 0 ? 2 : 0)
            | ((state & KeyEvent.META_ALT_MASK) != 0 ? 4 : 0);
    }
}
