package com.ziran.app;

import android.app.NativeActivity;

/** The love host: the native game owns the full-screen GLES surface. */
public final class LoveActivity extends NativeActivity {
    static {
        System.loadLibrary("ziran");
    }
}
