package com.ziran.app;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.graphics.Color;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import java.util.ArrayList;
import java.util.List;

/** One-shot platform results shared by optional Java service providers. */
public abstract class ResultActivity extends Activity implements ResultHost {
    protected int statusBarColor = Color.BLACK;
    protected int navigationBarColor = Color.BLACK;
    protected boolean edgeToEdge;
    /** Whether the scene draws under a bar for now. */
    protected boolean underStatus, underNavigation;

    @SuppressWarnings("deprecation")
    public final void setDarkSystemBars(int status, int navigation) {
        edgeToEdge = true;
        statusBarColor = status;
        navigationBarColor = navigation;
        if (Build.VERSION.SDK_INT >= 30)
            getWindow().setDecorFitsSystemWindows(false);
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams attributes = getWindow().getAttributes();
            attributes.layoutInDisplayCutoutMode = Build.VERSION.SDK_INT >= 30
                ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(attributes);
        }
        configureSystemBars();
        View decor = getWindow().getDecorView();
        decor.requestApplyInsets();
        decor.invalidate();
    }

    @SuppressWarnings("deprecation")
    protected final void configureSystemBars() {
        // As React Native's enableEdgeToEdge, which has a scrim before Android 10.
        boolean night = (getResources().getConfiguration().uiMode
                            & Configuration.UI_MODE_NIGHT_MASK)
            == Configuration.UI_MODE_NIGHT_YES;
        boolean dark = underNavigation && Build.VERSION.SDK_INT >= 26 && !night;
        getWindow().setStatusBarColor(underStatus ? Color.TRANSPARENT : statusBarColor);
        getWindow().setNavigationBarColor(!underNavigation ? navigationBarColor
                : Build.VERSION.SDK_INT >= 29              ? Color.TRANSPARENT
                : dark                                     ? 0xe6ffffff
                                                           : 0x801b1b1b);
        if (Build.VERSION.SDK_INT >= 29) {
            getWindow().setStatusBarContrastEnforced(false);
            getWindow().setNavigationBarContrastEnforced(false);
        }
        if (Build.VERSION.SDK_INT >= 30) {
            WindowInsetsController controller = getWindow().getInsetsController();
            if (controller != null) {
                int light = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                    | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
                controller.setSystemBarsAppearance(
                    dark ? WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS : 0,
                    light);
            }
        } else {
            View decor = getWindow().getDecorView();
            int flags = decor.getSystemUiVisibility();
            int behind = View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION;
            if (edgeToEdge || underStatus)
                flags |= behind;
            else
                flags &= ~behind;
            if (Build.VERSION.SDK_INT >= 23)
                flags &= ~View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR;
            if (dark)
                flags |= View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            else if (Build.VERSION.SDK_INT >= 26)
                flags &= ~View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR;
            decor.setSystemUiVisibility(flags);
        }
    }

    private volatile String programState;

    /** What the program last saved, here or before Android recreated the activity. */
    public final String programState() {
        return programState;
    }

    /** Keeps the state of a program that leaves the screen. Any thread may call it. */
    public final void keepProgramState(String state) {
        programState = state;
    }

    /** Android keeps the state across an update, but another program cannot read it. */
    private String programStateKey() {
        try {
            return "com.ziran.app.PROGRAM_STATE "
                + getPackageManager()
                      .getPackageInfo(getPackageName(), 0)
                      .lastUpdateTime;
        } catch (PackageManager.NameNotFoundException error) {
            throw new IllegalStateException(error);
        }
    }

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (state != null)
            programState = state.getString(programStateKey());
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        if (programState != null)
            state.putString(programStateKey(), programState);
    }

    private final Results results = new Results();
    private List<Intent> newIntents = new ArrayList<>();

    /** Keeps an intent that reached this open activity until its program reads it. */
    protected final void keepNewIntent(Intent intent) {
        newIntents.add(intent);
    }

    /** Hands over the kept intents in delivery order. Call on the UI thread. */
    public final List<Intent> takeNewIntents() {
        List<Intent> taken = newIntents;
        newIntents = new ArrayList<>();
        return taken;
    }

    public int registerResult(Result result) {
        return results.register(result);
    }
    public void removeResult(int id) {
        results.remove(id);
    }
    @Override
    protected void onDestroy() {
        results.cancelAll(RESULT_CANCELED);
        super.onDestroy();
    }
    @Override
    protected void onActivityResult(int request, int code, Intent data) {
        if (!results.deliver(request, code, data))
            super.onActivityResult(request, code, data);
    }
}
