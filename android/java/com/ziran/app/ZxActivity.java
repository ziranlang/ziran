package com.ziran.app;

import android.Manifest;
import android.animation.ValueAnimator;
import android.app.AppOpsManager;
import android.app.PendingIntent;
import android.app.PictureInPictureParams;
import android.app.RemoteAction;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Region;
import android.graphics.Typeface;
import android.graphics.drawable.Icon;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.os.Trace;
import android.provider.Settings;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.Spanned;
import android.text.TextWatcher;
import android.text.method.KeyListener;
import android.text.style.AbsoluteSizeSpan;
import android.text.style.CharacterStyle;
import android.text.style.ForegroundColorSpan;
import android.text.style.StrikethroughSpan;
import android.text.style.StyleSpan;
import android.text.style.UnderlineSpan;
import android.util.Rational;
import android.view.Choreographer;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeProvider;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputConnectionWrapper;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicReference;

/** Android drawing and native text editing for checked ZX applications. */
public class ZxActivity extends ResultActivity {
    private native void runtimeStart();
    private void nativeStart() {
        CheckedRuntime.call(() -> {
            runtimeWindowState("created");
            runtimeStart();
            return null;
        });
    }
    private native void runtimeStop();
    private void nativeStop() {
        CheckedRuntime.call(() -> {
            runtimeStop();
            return null;
        });
    }
    /** Android reports a hanging app after five seconds without an answer. */
    private static final long PAUSE_LIMIT_MS = 3000;
    private native void runtimeWindowState(String state);
    private void nativePause() {
        CheckedRuntime.callWithin(
            () -> runtimeWindowState("background"), PAUSE_LIMIT_MS);
    }
    private void nativeWindowState(String state) {
        if (!started)
            return;
        CheckedRuntime.post(() -> runtimeWindowState(state));
        requestFrame();
    }
    private native void runtimePictureEvent(String event);
    private void nativePictureEvent(String event) {
        CheckedRuntime.post(() -> runtimePictureEvent(event));
    }
    private native void runtimePlaybackVisibility(boolean visible, double time);
    private void nativePlaybackVisibility(boolean visible, double time) {
        CheckedRuntime.post(() -> runtimePlaybackVisibility(visible, time));
    }
    private native void runtimePrepareIcons();
    private native void runtimeTrimPictures(boolean scarce, boolean hidden);
    private native boolean runtimePictures();
    private native void runtimeGuestMemoryPressure();
    private native void nativeGpuTrim();
    private native void nativeGpuSurface(android.view.Surface surface);
    private native int nativeGpuCapture(int width, int height, int above, int below);
    private native void runtimeFrameInterval(double milliseconds);
    private native void runtimePressTime(double milliseconds);
    private native boolean nativeGpuPresented(int width, int height);
    private native void nativeTouchWaiting(double press);
    private native boolean runtimeTouchWaiting();
    private native void runtimeInputTimingBegin(
        long id, long eventUptime, long receivedUptime, long before, long after);
    private native void runtimeInputTimingEnd();
    private Bitmap gpuBitmap;
    private final Canvas gpuCanvas = new Canvas();
    public Bitmap gpuTarget(int width, int height) {
        if (gpuBitmap == null || gpuBitmap.getWidth() < width
            || gpuBitmap.getHeight() < height) {
            int w = Math.max(width, gpuBitmap == null ? 0 : gpuBitmap.getWidth());
            int h = Math.max(height, gpuBitmap == null ? 0 : gpuBitmap.getHeight());
            if (gpuBitmap != null)
                gpuBitmap.recycle();
            gpuBitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
            gpuCanvas.setBitmap(gpuBitmap);
        }
        return gpuBitmap;
    }
    public Canvas gpuCanvas(
        int width, int height, float x, float y, float sx, float sy) {
        gpuCanvas.restoreToCount(1);
        gpuCanvas.save();
        gpuCanvas.clipRect(0, 0, width, height);
        gpuCanvas.drawColor(0, PorterDuff.Mode.CLEAR);
        gpuCanvas.translate(-x, -y);
        gpuCanvas.scale(sx, sy);
        return gpuCanvas;
    }
    // Matches ZX_UI_PIXELS in zx/ui.h.
    private static final int FRAME_PIXELS = 2;
    private native int runtimeFrame(double time);
    private int nativeFrame(double time) {
        return CheckedRuntime.call(() -> runtimeFrame(time));
    }
    private native int runtimeFrameDelay(int unchanged);
    private native int runtimeFrameDeadline();

    private int advanceFrame(double time) {
        boolean tracing = Build.VERSION.SDK_INT < 29 || Trace.isEnabled();
        if (tracing)
            Trace.beginSection("ZX frame update");
        try {
            return nativeFrame(time);
        } finally {
            if (tracing)
                Trace.endSection();
        }
    }
    private native void runtimeTap(int x, int y, int modifiers);
    private native void runtimeContextMenu(int x, int y, int modifiers);
    private void nativeContextMenu(int x, int y, int modifiers) {
        CheckedRuntime.post(() -> runtimeContextMenu(x, y, modifiers));
    }
    private native int runtimePointer(int kind, int x, int y, int modifiers, int tool);
    private native void runtimeContacts(
        int action, int changed, int count, float[] contacts, int modifiers);
    private static final int BACKSPACE = 0xff08;
    private native boolean runtimeKey(
        int key, String text, int modifiers, boolean editing);
    private boolean nativeKey(int key, String text, int modifiers, boolean editing) {
        if (!editing || (key != KeyInput.ENTER && key != BACKSPACE))
            return CheckedRuntime.call(() -> runtimeKey(key, text, modifiers, editing));
        int revision = editorRevision + 1;
        AtomicReference<String[]> next = new AtomicReference<>();
        boolean handled = CheckedRuntime.call(() -> {
            if (!runtimeKey(key, text, modifiers, true))
                return false;
            next.set(afterStructuralKey(revision));
            return true;
        });
        if (handled) {
            editorRevision = revision;
            applyEditor(next.get(), revision, true);
        }
        return handled;
    }

    private String[] afterStructuralKey(int revision) {
        textRevision = revision;
        view.frames.request(true);
        return runtimeInput();
    }
    private native void runtimeFinishKey();
    private void nativeFinishKey() {
        CheckedRuntime.post(() -> runtimeFinishKey());
    }
    private native boolean runtimeText(String value, int anchor, int caret);
    private final class TextPost implements Runnable {
        private final SceneView.RuntimeFrames frames = view.frames;
        private String value;
        private int anchor, caret, revision;
        // Repeated adjacent deletes can share one immutable snapshot. Only the
        // runtime thread materializes the surviving prefix and suffix.
        private int gapStart, gapEnd;
        private boolean taken;
        private long sequence;

        // Only the UI thread changes the snapshot and gap. Once the runtime
        // takes a post, share its immutable string with a new queue entry.
        synchronized TextPost delete(
            int start, int end, int anchor, int caret, int revision, boolean latest) {
            if (end <= start || (gapEnd != gapStart && end != gapStart))
                return null;
            TextPost next = latest && !taken ? this : new TextPost();
            next.value = value;
            next.gapEnd = gapStart == gapEnd ? end : gapEnd;
            next.gapStart = start;
            next.anchor = anchor;
            next.caret = caret;
            next.revision = revision;
            return next;
        }

        synchronized boolean merge(String value, int anchor, int caret, int revision) {
            if (taken)
                return false;
            gapStart = gapEnd = 0;
            this.value = value;
            this.anchor = anchor;
            this.caret = caret;
            this.revision = revision;
            return true;
        }

        @Override
        public void run() {
            String text;
            int start, end, edited;
            synchronized (this) {
                taken = true;
                text = value;
                start = anchor;
                end = caret;
                edited = revision;
            }
            boolean tracing = Build.VERSION.SDK_INT < 29 || Trace.isEnabled();
            if (tracing)
                Trace.beginSection("ZX text input");
            boolean deferred;
            try {
                if (gapStart != gapEnd)
                    text = text.substring(0, gapStart) + text.substring(gapEnd);
                deferred = runtimeText(text, start, end);
            } finally {
                if (tracing)
                    Trace.endSection();
            }
            textRevision = edited;
            // The IME already displays a deferred edit. Keep the refresh deadline
            // armed without forcing a scene layout and a new GPU frame per key.
            if (deferred)
                frames.wake();
            else
                frames.request(true);
        }
    }
    private TextPost textPost;
    private int deletionStart = -1, deletionEnd;
    private void nativeText(Editable editable, int anchor, int caret) {
        int deletion = deletionStart;
        deletionStart = -1;
        TextPost post = textPost;
        if (deletion >= 0 && post != null && !editorLineBreak
            && post.value.length() - (post.gapEnd - post.gapStart)
                == editable.length() + deletionEnd - deletion) {
            synchronized (CheckedRuntime.class) {
                TextPost next = post.delete(deletion, deletionEnd, anchor, caret,
                    editorRevision, post.sequence == CheckedRuntime.posted());
                if (next != null) {
                    if (next != post) {
                        next.sequence = CheckedRuntime.post(next);
                        textPost = next;
                    }
                    return;
                }
            }
        }
        String value = editable.toString();
        int revision = editorRevision;
        // A newline can split a rich field. Drain earlier edits and bind the
        // new field before another IME commit can send the previous block again.
        if (editorLineBreak) {
            editorLineBreak = false;
            textPost = null;
            String[] input = CheckedRuntime.call(() -> {
                runtimeText(value, anchor, caret);
                return afterStructuralKey(revision);
            });
            if (input != null && (!focused.equals(input[0]) || !value.equals(input[1])))
                applyEditor(input, revision, true);
            return;
        }
        synchronized (CheckedRuntime.class) {
            if (post != null && post.sequence == CheckedRuntime.posted()
                && post.merge(value, anchor, caret, revision))
                return;
        }
        post = new TextPost();
        post.merge(value, anchor, caret, revision);
        post.sequence = CheckedRuntime.post(post);
        textPost = post;
    }
    private boolean editorBatch, editorBatchText, editorBatchSelection, editorLineBreak;
    private void flushEditor() {
        boolean text = editorBatchText, selection = editorBatchSelection;
        editorBatchText = editorBatchSelection = false;
        if (editor == null || !started)
            return;
        int anchor = editor.getSelectionStart(), caret = editor.getSelectionEnd();
        if (text)
            nativeText(editor.getText(), anchor, caret);
        else if (selection && anchor >= 0 && caret >= 0)
            nativeSelection(anchor, caret);
    }
    private native void runtimeSelection(int anchor, int caret);
    private void nativeSelection(int anchor, int caret) {
        int revision = editorRevision;
        CheckedRuntime.post(() -> {
            runtimeSelection(anchor, caret);
            textRevision = revision;
            view.frames.request(true);
        });
    }
    private native boolean runtimeDismiss();
    private native boolean runtimePointerYield(int x, int y, int dx, int dy);
    private native void runtimePan(int dx, int dy, int gesture, float x, float y);
    private native void nativeFinger(int gesture, boolean released, float x, float y,
        double time, float speedX, float speedY, int slowest);
    private native void runtimePanEnd(float x, float y, int slowest, float density);
    private native boolean runtimePanTouch(
        int x, int y, int gesture, float touchX, float touchY);
    // Text that a long press selects. The places are those of zx_ui_text_ends.
    private native boolean runtimeTouchMenu(int x, int y);
    private native boolean runtimeTextHold(int x, int y);
    private native void runtimeTextPull(int x, int y);
    private native void runtimeTextGrip(boolean last, int x, int y, boolean taken);
    private native void runtimeTextAll();
    private native void runtimeTextClear();
    private native String runtimeTextSelected();
    private native int[] runtimeTextEnds();

    // The word around a place in a text whose script doesn't separate them. Android
    // has the dictionaries.
    public int[] word(String text, int at) {
        java.text.BreakIterator words = java.text.BreakIterator.getWordInstance();
        words.setText(text);
        int end = words.following(at);
        return new int[] {words.previous(), end};
    }
    private native void runtimeEditorScroll(int dy);
    private native void runtimeViewport(int width, int height, float density);
    private void nativeViewport(int width, int height, float density) {
        CheckedRuntime.post(() -> runtimeViewport(width, height, density));
    }
    private native String[] runtimeInput();
    private native String[] runtimeAutofill();
    private native String[] runtimeNativeViews();
    private native boolean runtimeAutofillValue(String id, String value);
    private native String[] runtimeNode(int id);
    private String[] nativeNode(int id) {
        return CheckedRuntime.call(() -> runtimeNode(id));
    }
    private native boolean runtimeRange(int id, double value, int direction);
    private boolean nativeRange(int id, double value, int direction) {
        return CheckedRuntime.call(() -> {
            boolean moved = runtimeRange(id, value, direction);
            if (moved)
                view.frames.wake();
            return moved;
        });
    }
    private native boolean runtimeAction(int id, int action);
    private boolean nativeAction(int id, int action) {
        return CheckedRuntime.call(() -> {
            boolean handled = runtimeAction(id, action);
            if (handled)
                view.frames.wake();
            return handled;
        });
    }

    private final SvgRenderer vectors = new SvgRenderer();
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    // The runtime keeps the pictures. These answer the worker that decodes one.
    private static native byte[] nativePictureNext(int[] job);
    private static native int nativePictureReduce(int job, int width, int height);
    private static native void nativePictureDone(int job, Bitmap image);
    private boolean iconsScheduled;
    private final Runnable prepareIcons = () -> {
        if (this.started && !this.stopped)
            CheckedRuntime.post(this::runtimePrepareIcons);
    };
    private ThreadPoolExecutor imageWorker;
    private final AtomicBoolean picturesPending = new AtomicBoolean();
    private FrameLayout root;
    private SceneView view;
    private NativeViews nativeViews;
    private EditText editor;
    private EditorLayer editorLayer;
    private String[] editorLayout;
    private float editorScale, editorOffsetX, editorOffsetY;
    private int textChangeDepth, editorRevision;
    private final ArrayList<EditorRun> editorRuns = new ArrayList<>();
    private boolean pictureEnabled, pictureEntering;
    private volatile boolean pictureVisible, playbackEnabled;
    private boolean stopped, resumed, openingOwnScreen, watchingRecents;
    private final Handler playbackHandler = new Handler(Looper.getMainLooper());
    private final ZxPlaybackFrames playbackFrames = createPlaybackFrames();
    private boolean playbackVisibilityRequested;
    private int playbackVisibility = -1;
    private final BroadcastReceiver recentsReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if ("recentapps".equals(intent.getStringExtra("reason"))) {
                enterPictureWindow();
            }
        }
    };
    private int editorDefaultHighlight, editorSelectionColor;
    private boolean editorSelectionForeground;
    private ForegroundColorSpan editorSelectionSpan;
    private void updateSelectionColor() {
        if (editor == null)
            return;
        Editable text = editor.getText();
        if (editorSelectionSpan != null) {
            text.removeSpan(editorSelectionSpan);
            editorSelectionSpan = null;
        }
        int a = editor.getSelectionStart(), b = editor.getSelectionEnd();
        if (editorSelectionForeground && a >= 0 && b >= 0 && a != b) {
            editorSelectionSpan = new ForegroundColorSpan(editorSelectionColor);
            text.setSpan(editorSelectionSpan, Math.min(a, b), Math.max(a, b),
                Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        }
    }
    private String focused = "";
    private float scale = 1, offsetX, offsetY;
    private boolean updating, starting, started, framePending;
    private int textRevision;
    private KeyListener editorKeys;
    private int configuredType = -1, maximumLength = -2, appliedCaretToken,
                appliedSelectionToken;
    private boolean systemBarsConfigured;
    private Runnable unregisterBack;

    @Override
    public void onCreate(Bundle state) {
        super.onCreate(state);
        // Gesture navigation on newer targets can bypass Activity.onBackPressed.
        // Keep IME handling ahead of the app and route both APIs through the same UI.
        if (Build.VERSION.SDK_INT >= 33) {
            android.window.OnBackInvokedDispatcher dispatcher =
                getOnBackInvokedDispatcher();
            android.window.OnBackInvokedCallback back = this::onBackPressed;
            dispatcher.registerOnBackInvokedCallback(
                android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT, back);
            unregisterBack = () -> dispatcher.unregisterOnBackInvokedCallback(back);
        }
        openProgram(state);
    }

    private StartPicture startPicture;
    private View launchLayout;

    // Resolve the compiled resource ID directly. A development application ID
    // can differ from the namespace used to link its Android resources.
    private int launchResource() {
        try {
            Bundle metadata =
                getPackageManager()
                    .getApplicationInfo(getPackageName(), PackageManager.GET_META_DATA)
                    .metaData;
            return metadata == null ? 0 : metadata.getInt("com.ziran.app.launchLayout");
        } catch (PackageManager.NameNotFoundException e) {
            throw new IllegalStateException(e);
        }
    }

    void openProgram(Bundle state) {
        int layout = launchResource();
        if (layout == 0)
            startPicture = new StartPicture(this);
        CheckedRuntime.attach(this, null);
        createView(layout);
        starting = true;
        CheckedRuntime.post(() -> {
            runtimeWindowState("created");
            runtimeStart();
            runOnUiThread(this::programStarted);
        });
    }

    private void programStarted() {
        // The Activity may have closed before this arrived.
        if (!starting)
            return;
        starting = false;
        started = true;
        updateMotionScale();
        updatePlaybackVisibility();
        updatePlaybackFrame();
        requestFrame();
        if (!stopped)
            nativeWindowState("started");
        if (resumed)
            nativeWindowState("active");
        else {
            nativePause();
            if (stopped)
                nativeWindowState("stopped");
        }
    }

    static void applyContentInsets(View content, WindowInsets insets) {
        if (Build.VERSION.SDK_INT >= 30) {
            android.graphics.Insets bars =
                insets.getInsets(WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
            content.setPadding(bars.left, bars.top, bars.right, bars.bottom);
        } else {
            // The decor has already removed what it handles itself. The rest, with
            // the keyboard when the window draws behind the bars, is left to us.
            content.setPadding(insets.getSystemWindowInsetLeft(),
                insets.getSystemWindowInsetTop(), insets.getSystemWindowInsetRight(),
                insets.getSystemWindowInsetBottom());
        }
    }

    private int reachAbove, reachBelow;

    /**
     * How high the status and the navigation bar at the bottom are, in pixels, or 0 for
     * one that is not asked for.
     */
    @SuppressWarnings("deprecation")
    public int[] barHeights(boolean status, boolean navigation) {
        WindowInsets insets = Build.VERSION.SDK_INT >= 23 && root != null
            ? root.getRootWindowInsets()
            : null;
        if (insets == null)
            return new int[2];
        int above = Build.VERSION.SDK_INT >= 30
            ? insets.getInsetsIgnoringVisibility(WindowInsets.Type.statusBars()).top
            : insets.getStableInsetTop();
        int below = Build.VERSION.SDK_INT >= 30
            ? insets.getInsetsIgnoringVisibility(WindowInsets.Type.navigationBars())
                  .bottom
            : insets.getStableInsetBottom();
        return new int[] {status ? above : 0, navigation ? below : 0};
    }

    /**
     * Lets the scene draw under the status bar, and under the navigation bar too, for
     * something that covers the screen. Everything else keeps its place.
     */
    public void drawUnderBars(boolean status, boolean navigation) {
        runOnUiThread(() -> {
            if (root == null || underStatus == status && underNavigation == navigation)
                return;
            int[] bars = barHeights(status, navigation);
            underStatus = status;
            underNavigation = navigation;
            reachAbove = bars[0];
            reachBelow = bars[1];
            configureSystemBars();
            // Before Android 11 the decor keeps the insets for itself again, and the
            // root does not hear that they are gone.
            if (!status && !edgeToEdge && Build.VERSION.SDK_INT < 30)
                root.setPadding(0, 0, 0, 0);
            root.requestApplyInsets();
            view.requestLayout();
            requestFrame();
        });
    }

    private void createView(int layout) {
        getWindow().setSoftInputMode(
            WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
        // The root owns the union of IME, cutout and system bar insets. Do
        // not also let decor resize the content for the same keyboard.
        if (Build.VERSION.SDK_INT >= 30)
            getWindow().setDecorFitsSystemWindows(false);
        root = new FrameLayout(this) {
            private final Paint barPaint = new Paint();

            @Override
            protected void onDraw(Canvas canvas) {
                super.onDraw(canvas);
                // Android 15 ignores Window bar colors. Only paint the bar strips,
                // never the IME or the cutout padding owned by applyContentInsets.
                if (Build.VERSION.SDK_INT >= 35 && edgeToEdge) {
                    WindowInsets insets = getRootWindowInsets();
                    if (insets == null)
                        return;
                    android.graphics.Insets status =
                        insets.getInsets(WindowInsets.Type.statusBars());
                    android.graphics.Insets nav =
                        insets.getInsets(WindowInsets.Type.navigationBars());
                    int w = getWidth(), h = getHeight();
                    barPaint.setColor(statusBarColor);
                    canvas.drawRect(0, 0, w, status.top, barPaint);
                    barPaint.setColor(navigationBarColor);
                    if (nav.left > 0)
                        canvas.drawRect(0, 0, nav.left, h, barPaint);
                    if (nav.right > 0)
                        canvas.drawRect(w - nav.right, 0, w, h, barPaint);
                    if (nav.bottom > 0)
                        canvas.drawRect(0, h - nav.bottom, w, h, barPaint);
                }
            }
        };
        root.setBackgroundColor(Color.BLACK);
        root.setClipChildren(false);
        root.setClipToPadding(false);
        if (Build.VERSION.SDK_INT >= 35)
            root.setWillNotDraw(false);
        view = new SceneView();
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));
        nativeViews = new NativeViews(this);
        root.addView(nativeViews, new FrameLayout.LayoutParams(-1, -1));
        if (layout != 0) {
            view.frames.launchPending = true;
            launchLayout = getLayoutInflater().inflate(layout, root, false);
            root.addView(launchLayout);
        }
        root.setOnApplyWindowInsetsListener((content, insets) -> {
            applyContentInsets(content, insets);
            requestFrame();
            return insets;
        });
        setContentView(root);
        configureSystemBars();
        root.requestApplyInsets();
    }

    final void showView() {
        createView(0);
        try {
            nativeStart();
            started = true;
        } catch (IllegalArgumentException error) {
            nativeStop();
            throw error;
        }
        updateMotionScale();
        requestFrame();
    }

    // The last frame requesting tilt owns a short lease. A removed view cannot
    // keep a sensor registered, even if it never gets a final frame callback.
    private final class Tilt implements SensorEventListener, Runnable {
        private final SensorManager manager =
            (SensorManager) getSystemService(SENSOR_SERVICE);
        private final Sensor gravity =
            manager == null ? null : manager.getDefaultSensor(Sensor.TYPE_GRAVITY);
        private long lastRequest;
        private boolean listening, calibrated;
        private float centerX, centerY;
        private int sample, rotation;

        int read() {
            if (!resumed || gravity == null)
                return 0;
            lastRequest = SystemClock.uptimeMillis();
            if (!listening) {
                listening = manager.registerListener(this, gravity, 33333);
                if (listening)
                    playbackHandler.postDelayed(this, 350);
            }
            return sample;
        }

        public void run() {
            long remaining = lastRequest + 350 - SystemClock.uptimeMillis();
            if (remaining > 0)
                playbackHandler.postDelayed(this, remaining);
            else
                stop();
        }

        void stop() {
            if (listening)
                manager.unregisterListener(this);
            playbackHandler.removeCallbacks(this);
            listening = calibrated = false;
            sample = 0;
        }

        @Override
        public void onAccuracyChanged(Sensor sensor, int accuracy) {
        }

        @Override
        public void onSensorChanged(SensorEvent event) {
            if (!listening)
                return;
            float x = event.values[0], y = event.values[1], z = event.values[2];
            int angle = getWindowManager().getDefaultDisplay().getRotation();
            float right = angle == Surface.ROTATION_90 ? -y
                : angle == Surface.ROTATION_270        ? y
                : angle == Surface.ROTATION_180        ? -x
                                                       : x;
            float up = angle == Surface.ROTATION_90 ? x
                : angle == Surface.ROTATION_270     ? -x
                : angle == Surface.ROTATION_180     ? -y
                                                    : y;
            float pitch = (float) Math.atan2(up, z);
            if (!calibrated || rotation != angle) {
                rotation = angle;
                centerX = right;
                centerY = pitch;
                calibrated = true;
            }
            int dx =
                Math.round(Math.max(-1f, Math.min(1f, (right - centerX) / 3f)) * 1000);
            int dy =
                Math.round(Math.max(-1f, Math.min(1f, (pitch - centerY) * 3f)) * 1000);
            sample = (dx << 16) | (dy & 65535);
        }
    }

    private Tilt tilt;
    private int sampleTilt() {
        if (Looper.myLooper() != Looper.getMainLooper())
            return CheckedRuntime.uiCall(this::sampleTilt);
        if (tilt == null)
            tilt = new Tilt();
        return tilt.read();
    }

    @Override
    protected void onPause() {
        if (tilt != null)
            tilt.stop();
        if (started)
            view.rememberReaderFocus();
        resumed = false;
        watchRecents(false);
        if (started) {
            flushEditor();
            nativePause();
        }
        super.onPause();
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        // The program saves when it is paused, on its own thread.
        if (started)
            CheckedRuntime.callWithin(() -> {}, 2000);
        super.onSaveInstanceState(state);
    }

    @Override
    protected void onStart() {
        super.onStart();
        stopped = false;
        nativeWindowState("started");
        updateMotionScale();
        updatePlaybackVisibility();
        updatePlaybackFrame();
    }

    @Override
    protected void onStop() {
        super.onStop();
        if (startPicture != null)
            startPicture.stop();
        stopped = true;
        nativeWindowState("stopped");
        pictureEntering = false;
        updatePlaybackVisibility();
        updatePlaybackFrame();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        // The alarm service reads which reminder opened a running app.
        if (intent.hasExtra("com.ziran.modules.OPEN")) {
            setIntent(intent);
        }
        // Only a program with declared activities reads new intents.
        if (getClass() != ZxActivity.class) {
            keepNewIntent(intent);
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        resumed = true;
        nativeWindowState("active");
        openingOwnScreen = false;
        pictureEntering = false;
        if (pictureEnabled) {
            updatePictureWindowParams();
            watchRecents(true);
        }
    }

    private boolean pictureInPictureAvailable() {
        return Build.VERSION.SDK_INT >= 26
            && getPackageManager().hasSystemFeature(
                PackageManager.FEATURE_PICTURE_IN_PICTURE);
    }

    private boolean allowsPictureInPicture() {
        AppOpsManager ops = (AppOpsManager) getSystemService(APP_OPS_SERVICE);
        return ops != null
            && ops.checkOpNoThrow(AppOpsManager.OPSTR_PICTURE_IN_PICTURE,
                   android.os.Process.myUid(), getPackageName())
            == AppOpsManager.MODE_ALLOWED;
    }

    private String pictureAction = "";
    private final BroadcastReceiver pictureActionReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (started && pictureVisible && pictureEnabled
                && !pictureAction.isEmpty()) {
                nativePictureEvent("action");
                requestFrame();
            }
        }
    };

    private PictureInPictureParams pictureWindowParams() {
        PictureInPictureParams.Builder builder =
            new PictureInPictureParams.Builder().setAspectRatio(new Rational(4, 5));
        if (Build.VERSION.SDK_INT >= 31) {
            builder.setAutoEnterEnabled(
                pictureEnabled && !openingOwnScreen && allowsPictureInPicture());
        }
        ArrayList<RemoteAction> actions = new ArrayList<>();
        if (!pictureAction.isEmpty()) {
            Intent intent = new Intent(getPackageName() + ".PICTURE_ACTION")
                                .setPackage(getPackageName());
            PendingIntent pending = PendingIntent.getBroadcast(
                this, 0, intent, PendingIntent.FLAG_IMMUTABLE);
            Icon icon = Icon.createWithResource(this, android.R.drawable.ic_media_play);
            actions.add(new RemoteAction(icon, pictureAction, pictureAction, pending));
        }
        builder.setActions(actions);
        return builder.build();
    }

    private void updatePictureWindowParams() {
        if (Build.VERSION.SDK_INT >= 26 && pictureInPictureAvailable()
            && !isFinishing()) {
            setPictureInPictureParams(pictureWindowParams());
        }
    }

    private void configurePictureInPicture(boolean enabled, String label) {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            runOnUiThread(() -> configurePictureInPicture(enabled, label));
            return;
        }
        String next = enabled && label != null ? label : "";
        if (!pictureInPictureAvailable()
            || (pictureEnabled == enabled && next.equals(pictureAction)))
            return;
        if (pictureAction.isEmpty() && !next.isEmpty()) {
            IntentFilter filter =
                new IntentFilter(getPackageName() + ".PICTURE_ACTION");
            if (Build.VERSION.SDK_INT >= 33)
                registerReceiver(
                    pictureActionReceiver, filter, Context.RECEIVER_NOT_EXPORTED);
            else
                registerReceiver(pictureActionReceiver, filter);
        } else if (!pictureAction.isEmpty() && next.isEmpty()) {
            unregisterReceiver(pictureActionReceiver);
        }
        pictureAction = next;
        pictureEnabled = enabled;
        updatePictureWindowParams();
        watchRecents(enabled && resumed);
    }

    private boolean enterPictureWindow() {
        if (Looper.myLooper() != Looper.getMainLooper())
            return CheckedRuntime.uiCall(this::enterPictureWindow);
        if (!pictureEnabled || !pictureInPictureAvailable() || pictureEntering
            || pictureVisible || isInPictureInPictureMode() || openingOwnScreen
            || isFinishing() || !allowsPictureInPicture()) {
            return false;
        }
        pictureEntering = true;
        try {
            if (enterPictureInPictureMode(pictureWindowParams())) {
                return true;
            }
        } catch (IllegalStateException | IllegalArgumentException refused) {
            android.util.Log.w("Ziran", "Picture-in-picture was refused", refused);
        }
        pictureEntering = false;
        return false;
    }

    @Override
    protected void onUserLeaveHint() {
        super.onUserLeaveHint();
        enterPictureWindow();
    }

    private void watchRecents(boolean watch) {
        if (watchingRecents == watch) {
            return;
        }
        if (watch) {
            IntentFilter filter = new IntentFilter(Intent.ACTION_CLOSE_SYSTEM_DIALOGS);
            if (Build.VERSION.SDK_INT >= 33) {
                registerReceiver(
                    recentsReceiver, filter, Context.RECEIVER_NOT_EXPORTED);
            } else {
                registerReceiver(recentsReceiver, filter);
            }
        } else {
            unregisterReceiver(recentsReceiver);
        }
        watchingRecents = watch;
    }

    @Override
    public void startActivityForResult(Intent intent, int request, Bundle options) {
        boolean hold = pictureEnabled && intent != null
            && (intent.getFlags()
                   & (Intent.FLAG_ACTIVITY_NEW_TASK
                       | Intent.FLAG_ACTIVITY_NEW_DOCUMENT))
                == 0;
        if (hold) {
            openingOwnScreen = true;
            updatePictureWindowParams();
        }
        try {
            super.startActivityForResult(intent, request, options);
        } catch (RuntimeException error) {
            if (hold) {
                openingOwnScreen = false;
                updatePictureWindowParams();
            }
            throw error;
        }
    }

    @Override
    public void onPictureInPictureModeChanged(
        boolean visible, Configuration configuration) {
        super.onPictureInPictureModeChanged(visible, configuration);
        pictureEntering = false;
        if (pictureVisible != visible) {
            pictureVisible = visible;
            if (started) {
                nativePictureEvent(
                    visible ? "picture" : (stopped ? "dismiss" : "restore"));
                requestFrame();
            }
        }
    }

    private boolean keepScreenOn(boolean enabled) {
        runOnUiThread(() -> {
            if (enabled) {
                getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            } else {
                getWindow().clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
            }
        });
        return true;
    }

    private boolean configureBackgroundPlayback(boolean enabled, String status) {
        if (Looper.myLooper() != Looper.getMainLooper())
            return CheckedRuntime.uiCall(
                () -> configureBackgroundPlayback(enabled, status));
        if (!playbackVisibilityRequested) {
            playbackVisibilityRequested = true;
            playbackHandler.post(this::updatePlaybackVisibility);
        }
        boolean accepted = true;
        if (enabled || playbackEnabled) {
            accepted = SessionPlaybackService.configure(this, enabled, status);
        }
        if (enabled && accepted && !playbackEnabled && resumed) {
            requestPlaybackNotification();
        }
        playbackEnabled = enabled && accepted;
        updatePlaybackFrame();
        if (playbackEnabled) {
            dispatchPlaybackFrame();
        }
        return accepted;
    }

    private void requestPlaybackNotification() {
        if (Build.VERSION.SDK_INT >= 33
            && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)
                != PackageManager.PERMISSION_GRANTED
            && !getPreferences(MODE_PRIVATE)
                .getBoolean("asked_playback_notifications", false)) {
            getPreferences(MODE_PRIVATE)
                .edit()
                .putBoolean("asked_playback_notifications", true)
                .apply();
            requestPermissions(
                new String[] {Manifest.permission.POST_NOTIFICATIONS}, 0);
        }
    }

    @Override
    public void onConfigurationChanged(Configuration configuration) {
        super.onConfigurationChanged(configuration);
        updateMotionScale();
    }

    private native void runtimeMotionScale(float scale, boolean dark);
    /**
     * What Android multiplies the time of this app's animations by. A phone can set
     * another scale than its settings name: a Moto e6 halves it, a battery saver may
     * stop animations. Android 10 to 12 keep that to themselves.
     */
    private float motionScale() {
        if (Build.VERSION.SDK_INT >= 33)
            return ValueAnimator.getDurationScale();
        if (Build.VERSION.SDK_INT <= 28) {
            try {
                java.lang.reflect.Field scale =
                    ValueAnimator.class.getDeclaredField("sDurationScale");
                scale.setAccessible(true);
                return scale.getFloat(null);
            } catch (ReflectiveOperationException error) {
                android.util.Log.w(
                    "Ziran", "Cannot read the speed of animations", error);
            }
        }
        return Settings.Global.getFloat(
            getContentResolver(), Settings.Global.ANIMATOR_DURATION_SCALE, 1);
    }

    /**
     * The owner can change the theme, and the speed of animations while the app is
     * hidden or under the quick settings.
     */
    private void updateMotionScale() {
        if (!started)
            return;
        float scale = motionScale();
        boolean dark = (getResources().getConfiguration().uiMode
                           & Configuration.UI_MODE_NIGHT_MASK)
            == Configuration.UI_MODE_NIGHT_YES;
        CheckedRuntime.post(() -> runtimeMotionScale(scale, dark));
    }

    private void updatePlaybackVisibility() {
        int visible = stopped ? 0 : 1;
        if (started && playbackVisibilityRequested && playbackVisibility != visible) {
            playbackVisibility = visible;
            nativePlaybackVisibility(!stopped, SystemClock.uptimeMillis());
        }
    }

    private boolean serviceFrames;

    /**
     * An attached foreground service can keep timers alive without drawing. UI thread
     * only.
     */
    public void setServiceFrames(boolean active) {
        serviceFrames = active;
        updatePlaybackFrame();
    }

    private void updatePlaybackFrame() {
        playbackFrames.update(started && stopped && (playbackEnabled || serviceFrames));
    }

    private void dispatchPlaybackFrame() {
        playbackFrames.wake();
    }

    private ZxPlaybackFrames createPlaybackFrames() {
        return new ZxPlaybackFrames(new ZxPlaybackFrames.Host() {
            public long now() {
                return SystemClock.uptimeMillis();
            }
            public void postRuntime(Runnable command) {
                CheckedRuntime.post(command);
            }
            public void postUi(Runnable command) {
                runOnUiThread(command);
            }
            public void postAtTime(Runnable command, long time) {
                playbackHandler.postAtTime(command, time);
            }
            public void remove(Runnable command) {
                playbackHandler.removeCallbacks(command);
            }
            public void frame(long time) {
                advanceFrame(time);
            }
            public int deadline() {
                return runtimeFrameDeadline();
            }
        });
    }

    private void discardIcons() {
        if (view != null)
            view.removeCallbacks(prepareIcons);
        iconsScheduled = false;
    }

    @Override
    public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (!started)
            return;
        boolean hidden = stopped;
        CheckedRuntime.post(() -> trimMemory(level, hidden));
    }

    private void trimMemory(int level, boolean hidden) {
        if (level >= TRIM_MEMORY_RUNNING_LOW && level != TRIM_MEMORY_UI_HIDDEN)
            runtimeGuestMemoryPressure();
        boolean away = hidden || level >= TRIM_MEMORY_UI_HIDDEN;
        if (away)
            discardIcons();
        runtimeTrimPictures(level >= TRIM_MEMORY_RUNNING_LOW, away);
        nativeGpuTrim();
    }

    @Override
    protected void onDestroy() {
        if (unregisterBack != null) {
            unregisterBack.run();
            unregisterBack = null;
        }
        watchRecents(false);
        if (!pictureAction.isEmpty())
            unregisterReceiver(pictureActionReceiver);
        detachRuntime();
        super.onDestroy();
    }

    private void releaseImages() {
        discardIcons();
        if (imageWorker != null) {
            imageWorker.shutdownNow();
            boolean interrupted = false;
            for (;;) {
                try {
                    if (imageWorker.awaitTermination(1, TimeUnit.SECONDS))
                        break;
                } catch (InterruptedException error) {
                    interrupted = true;
                }
            }
            if (interrupted)
                Thread.currentThread().interrupt();
            imageWorker = null;
        }
    }

    void detachRuntime() {
        if (starting) {
            CheckedRuntime.call(() -> null);
            starting = false;
            started = true;
        }
        if (started) {
            flushEditor();
            started = false;
            if (playbackEnabled) {
                SessionPlaybackService.configure(this, false, "");
                playbackEnabled = false;
            }
            updatePlaybackFrame();
            SceneView.RuntimeFrames frames = view.frames;
            CheckedRuntime.call(() -> {
                runtimeWindowState("destroyed");
                frames.stop();
                releaseImages();
                runtimeStop();
                return null;
            });
        }
        CheckedRuntime.detach(this);
        // The runtime no longer places these.
        if (nativeViews != null)
            nativeViews.show(null);
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (started) {
            int code = KeyInput.code(event);
            boolean editing = editor != null && editor.hasFocus();
            // Android owns local deletion, including selections and graphemes.
            // Only the block boundary needs a synchronous native join decision.
            if (editing && code == BACKSPACE && event.hasNoModifiers()
                && editor.getKeyListener() != null && editor.isEnabled()
                && (editor.getSelectionStart() > 0 || editor.getSelectionEnd() > 0))
                return super.dispatchKeyEvent(event);
            flushEditor();
            if (code != 0) {
                if (event.getAction() == KeyEvent.ACTION_DOWN) {
                    String text = KeyInput.text(event);
                    int modifiers = KeyInput.modifiers(event.getMetaState());
                    if (!editing) {
                        CheckedRuntime.post(
                            () -> runtimeKey(code, text, modifiers, false));
                        return true;
                    }
                    if (nativeKey(code, text, modifiers, true))
                        return true;
                    // Let Android publish text and selection together. Only a key
                    // that changed neither needs a separate handler refresh.
                    int revision = editorRevision;
                    boolean consumed = super.dispatchKeyEvent(event);
                    if (started && editorRevision == revision)
                        nativeFinishKey();
                    return consumed;
                }
                if (!editing)
                    return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }

    @Override
    public boolean dispatchTouchEvent(MotionEvent event) {
        if (started)
            flushEditor();
        return super.dispatchTouchEvent(event);
    }

    @Override
    public void onBackPressed() {
        if (!started) {
            closeProgram();
            return;
        }
        if (view.selection.dismiss())
            return;
        flushEditor();
        CheckedRuntime.post(() -> {
            boolean handled = runtimeDismiss();
            runOnUiThread(() -> {
                if (!handled) {
                    if (!isFinishing())
                        closeProgram();
                } else if (started) {
                    requestFrame();
                }
            });
        });
    }

    void closeProgram() {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            runOnUiThread(this::closeProgram);
            return;
        }
        super.onBackPressed();
    }

    // A service wake asks for a poll, without invalidating an unchanged scene.
    public void scheduleServiceFrame() {
        view.frames.wake();
        if (playbackEnabled) {
            runOnUiThread(this::dispatchPlaybackFrame);
        }
    }

    public void requestFrame() {
        if (Looper.myLooper() != Looper.getMainLooper()) {
            view.frames.request(true);
            return;
        }
        if (framePending || view == null)
            return;
        framePending = true;
        root.post(() -> {
            framePending = false;
            if (!started)
                return;
            updateTransform(view.getWidth(), view.getHeight());
            SceneView.RuntimeFrames frames = view.frames;
            CheckedRuntime.post(() -> frames.request(true));
        });
    }

    private boolean accessibilityEnabled() {
        return ((AccessibilityManager) getSystemService(ACCESSIBILITY_SERVICE))
            .isEnabled();
    }

    // FIELDS come from the frame itself. Asking for them here would hold up touches
    // while the program works on the next frame.
    private void notifySceneChanged(String[] fields) {
        if (Build.VERSION.SDK_INT >= 26 && started)
            view.autofill.update(fields, getResources().getDisplayMetrics().density);
        // A reactive render can replace or renumber any virtual child.
        if (accessibilityEnabled()) {
            AccessibilityEvent event = AccessibilityEvent.obtain(
                AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
            event.setContentChangeTypes(AccessibilityEvent.CONTENT_CHANGE_TYPE_SUBTREE);
            view.sendAccessibilityEventUnchecked(event);
        }
    }

    private final Paint.FontMetrics labelMetrics = new Paint.FontMetrics();
    private Fonts fonts;
    private Fonts fonts() {
        if (fonts == null)
            fonts = new Fonts(getAssets());
        return fonts;
    }
    /** What the font lists of the scene name, each list with one name per line. */
    public boolean useFonts(String[] lists) {
        return fonts().use(lists);
    }
    private void font(float size, int weight, int italic) {
        paint.setTextSize(size);
        paint.setLetterSpacing(0);
        fonts().apply(paint, weight, italic);
    }
    /** See Paragraph.lines. */
    public int[] paragraph(String text, int width, int how, int[] runs, float[] sizes,
        double height, int most) {
        for (int i = 0; i < sizes.length; i++)
            sizes[i] *= textScale();
        for (int i = 3; i < runs.length; i += 4)
            runs[i] = Math.round(runs[i] * textScale());
        return Paragraph.lines(fonts(), text, Math.round(width * textScale()), how,
            runs, sizes, (float) height * textScale(), most);
    }
    private void updateSystemBars(int background) {
        // The scene repaints its whole content area every frame and the insets
        // listener keeps that content above every system bar. The activity only
        // keeps the configured scrims and light icons when the scene repaints.
        if (systemBarsConfigured)
            return;
        if (Looper.myLooper() != Looper.getMainLooper()) {
            runOnUiThread(() -> updateSystemBars(background));
            return;
        }
        systemBarsConfigured = true;
        configureSystemBars();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        nativeWindowState(hasFocus ? "focus" : "blur");
        if (hasFocus) {
            updateMotionScale();
            if (started && view.pausedResource != null)
                view.postOnAnimation(view::restoreReaderFocus);
        }
        // SystemUI re-applies bar appearance when the keyguard or the shade
        // goes away, which can leave dark icons over dark bars. Assert
        // the configured look again on every focus gain.
        if (hasFocus && systemBarsConfigured
            && Looper.myLooper() == Looper.getMainLooper())
            configureSystemBars();
    }

    /* Android rounds advances and letter spacing to whole pixels of the size it is
     * given. That is the size on the display, so text is as wide as in other apps. */
    private float textScale;
    private float textScale() {
        if (textScale == 0)
            textScale = getResources().getDisplayMetrics().density;
        return textScale;
    }
    /** The advance as drawn, in units of the layout. */
    public int measure(String text, float size, int weight, int italic, float spacing) {
        font(size * textScale(), weight, italic);
        paint.setLetterSpacing(size > 0 ? spacing / size : 0);
        int width = (int) Math.ceil(paint.measureText(text) / textScale());
        paint.setLetterSpacing(0);
        return width;
    }
    /* The height of a drawn text, then the font's ascent, descent and line gap. */
    public int[] fontMetrics(float size, int weight, int italic) {
        font(size, weight, italic);
        paint.getFontMetrics(labelMetrics);
        int height = (int) Math.ceil(labelMetrics.descent - labelMetrics.ascent),
            above = Math.round(-labelMetrics.ascent),
            below = Math.round(labelMetrics.descent),
            gap = Math.round(labelMetrics.leading);
        // The same on the display, as its own texts count.
        paint.setTextSize(Math.round(size * textScale()));
        Paint.FontMetricsInt shown = paint.getFontMetricsInt();
        return new int[] {height, above, below, gap, -shown.ascent, shown.descent,
            shown.ascent - shown.top, shown.bottom - shown.descent};
    }
    /* How high a capital and a small letter are, in hundredths of a pixel. As React
     * Native's FontMetricsUtil it asks for letters that are a hundred times as large.
     */
    public int[] letterHeights(float size, int weight, int italic) {
        font(size, weight, italic);
        // Its paint doesn't know the features of the font, such as small capitals.
        paint.setFontFeatureSettings(null);
        paint.setTextSize(Math.round(size * textScale()) * 100f);
        android.graphics.Rect capital = new android.graphics.Rect(),
                              small = new android.graphics.Rect();
        paint.getTextBounds("T", 0, 1, capital);
        paint.getTextBounds("x", 0, 1, small);
        return new int[] {capital.height(), small.height()};
    }
    /* The high byte is 0 for an opaque color and alpha plus one for another. */
    private static int argb(int color) {
        int alpha = color >>> 24;
        return ((alpha == 0 ? 255 : alpha - 1) << 24) | (color & 0x00ffffff);
    }
    // Drawing revisits the same styles in interleaved order. Keep the measured
    // paint separate from boxes, layout measurements and the system editor.
    private static final class LabelPaint {
        final Paint paint;
        final Paint.FontMetrics metrics = new Paint.FontMetrics();
        int weight, italic, ascent;
        float size, spacing;

        LabelPaint(Paint base) {
            // Preserve the activity's text locales and default rendering flags.
            paint = new Paint(base);
        }
    }
    private final LabelPaint[] labels = new LabelPaint[32];
    private LabelPaint paintLabel(Canvas canvas, String text, int x, int y, float size,
        int color, int weight, int italic, float spacing) {
        int slot = ((int) (size * 8) * 31 + weight * 7 + italic) & (labels.length - 1);
        LabelPaint label = labels[slot];
        if (label == null || label.size != size || label.weight != weight
            || label.italic != italic || label.spacing != spacing) {
            if (label == null)
                labels[slot] = label = new LabelPaint(paint);
            label.paint.setTextSize(size);
            fonts().apply(label.paint, weight, italic);
            label.paint.setLetterSpacing(size > 0 ? spacing / size : 0);
            label.paint.getFontMetrics(label.metrics);
            label.paint.setTextSize(size * textScale());
            label.ascent = -label.paint.getFontMetricsInt().ascent;
            label.size = size;
            label.weight = weight;
            label.italic = italic;
            label.spacing = spacing;
        }
        label.paint.setColor(argb(color));
        float scale = textScale();
        int saved = canvas.save();
        canvas.scale(1 / scale, 1 / scale);
        // Letters stand on a whole pixel, as in Android's own texts.
        canvas.drawText(
            text, x * scale, Math.round(y * scale) + label.ascent, label.paint);
        canvas.restoreToCount(saved);
        return label;
    }
    public void drawLabel(Canvas canvas, String text, int x, int y, float size,
        int color, int weight, int italic, float spacing) {
        paintLabel(canvas, text, x, y, size, color, weight, italic, spacing);
    }
    public void drawClippedLabel(Canvas canvas, String text, int x, int y, float size,
        int color, int weight, int italic, int clipX, int clipY, int clipW, int clipH,
        float spacing, int decoration, int decorationColor) {
        int saved = 0;
        if (clipW > 0) {
            saved = canvas.save();
            canvas.clipRect(clipX, clipY, clipX + clipW, clipY + clipH);
        }
        LabelPaint label =
            paintLabel(canvas, text, x, y, size, color, weight, italic, spacing);
        if (decoration != 0) {
            Paint.FontMetrics metrics = label.metrics;
            Paint paint = label.paint;
            float baseline = y - metrics.ascent;
            float width = paint.measureText(text) / textScale();
            paint.setColor(argb(decorationColor));
            if ((decoration & 1) != 0)
                textLine(canvas, paint, decoration >> 2, x,
                    baseline + metrics.descent / 2 + 1, width);
            if ((decoration & 2) != 0)
                textLine(canvas, paint, decoration >> 2, x,
                    baseline + metrics.ascent / 3, width);
        }
        if (clipW > 0)
            canvas.restoreToCount(saved);
    }

    // The styles of src/ui/decoration.h: solid, double, dotted, dashed and wavy.
    private static void textLine(
        Canvas canvas, Paint paint, int style, float x, float top, float width) {
        final float thick = 1.5f, end = x + width;
        if (style < 2) {
            canvas.drawRect(x, top, end, top + 1, paint);
            if (style == 1)
                canvas.drawRect(x, top + 3, end, top + 4, paint);
            return;
        }
        float dash = style == 2 ? thick : 4 * thick;
        if (style < 4) {
            for (float at = x; at < end; at += dash + 2 * thick)
                canvas.drawRect(at, top, Math.min(at + dash, end), top + thick, paint);
            return;
        }
        final float wave = 9, bend = 5.5f;
        android.graphics.Path path = new android.graphics.Path();
        float middle = top + thick / 2;
        path.moveTo(x, middle);
        for (float at = x; at < end; at += wave)
            path.cubicTo(at + wave / 2, middle + bend, at + wave / 2, middle - bend,
                at + wave, middle);
        int saved = canvas.save();
        canvas.clipRect(x, top - bend, end, top + bend + thick);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(thick);
        canvas.drawPath(path, paint);
        paint.setStyle(Paint.Style.FILL);
        canvas.restoreToCount(saved);
    }

    // A worker takes the picture that is nearest by the time it is free.
    private void decodeNext() {
        int[] job = new int[2];
        byte[] bytes = nativePictureNext(job);
        if (job[0] == 0)
            return;
        // Native decoders finish the job without passing encoded bytes to Java.
        if (bytes != null)
            decodePicture(job[0], bytes, job[1] != 0);
        // One collection drains all completed images. Clear before collecting so a
        // concurrent completion will either be drained or schedule another pass.
        if (!picturesPending.compareAndSet(false, true))
            return;
        SceneView.RuntimeFrames frames = view.frames;
        CheckedRuntime.post(() -> {
            picturesPending.set(false);
            if (runtimePictures())
                frames.request(false);
        });
    }

    public void wakeDecoder() {
        if (imageWorker == null) {
            imageWorker = new ThreadPoolExecutor(
                2, 2, 3, TimeUnit.SECONDS, new LinkedBlockingQueue<>());
            imageWorker.allowCoreThreadTimeOut(true);
        }
        imageWorker.execute(this::decodeNext);
    }

    private Bitmap decodePicture(
        byte[] bytes, boolean file, BitmapFactory.Options options) throws IOException {
        if (!file)
            return BitmapFactory.decodeByteArray(bytes, 0, bytes.length, options);
        String path = new String(bytes, StandardCharsets.UTF_8);
        if (!path.startsWith("content:"))
            return BitmapFactory.decodeFile(path, options);
        try (
            InputStream input = getContentResolver().openInputStream(Uri.parse(path))) {
            return BitmapFactory.decodeStream(input, null, options);
        }
    }

    // Runs on a worker, or on the runtime thread for a picture that cannot wait. BYTES
    // are encoded, or the path of a FILE. Clears them, since they may be private.
    public void decodePicture(int job, byte[] bytes, boolean file) {
        Bitmap image = null;
        try {
            BitmapFactory.Options options = new BitmapFactory.Options();
            options.inJustDecodeBounds = true;
            decodePicture(bytes, file, options);
            int reduce = nativePictureReduce(job, options.outWidth, options.outHeight);
            if (reduce > 0) {
                options = new BitmapFactory.Options();
                options.inScaled = false;
                options.inPreferredConfig = Bitmap.Config.ARGB_8888;
                options.inSampleSize = reduce;
                image = decodePicture(bytes, file, options);
            }
        } catch (IOException | OutOfMemoryError | RuntimeException error) {
            image = null;
        } finally {
            nativePictureDone(job, image);
            Arrays.fill(bytes, (byte) 0);
            if (image != null)
                image.recycle();
        }
    }

    // The render thread lost its graphics context and the pictures in it.
    public void sceneLost() {
        view.requestCapture();
    }

    private Paint counter;

    // The number in the middle of a gauge, whose dial the scene draws.
    public void drawCounter(
        Canvas canvas, int x, int y, int w, int h, int value, float size, int color) {
        if (counter == null) {
            counter = new Paint(Paint.ANTI_ALIAS_FLAG);
            counter.setTextAlign(Paint.Align.CENTER);
            counter.setTypeface(Typeface.DEFAULT_BOLD);
        }
        String text = Integer.toString(value);
        counter.setTextSize(Math.min(size, 189f / text.length()));
        counter.setColor(color);
        canvas.save();
        canvas.translate(x + w * .5f, y + h * .5f);
        canvas.scale(w / 300f, h / 300f);
        canvas.drawText(
            text, 0, -(counter.ascent() + counter.descent()) * .5f, counter);
        canvas.restore();
    }

    public void drawSvg(Canvas canvas, float[] geometry, int[] styles, int x, int y,
        int width, int height) {
        vectors.draw(canvas, geometry, styles, x, y, width, height);
    }

    private void updateTransform(int width, int height) {
        if (width <= 0 || height <= 0)
            return;
        scale = getResources().getDisplayMetrics().density;
        offsetX = 0;
        offsetY = 0;
        nativeViewport(SceneViewport.extent(width, scale),
            SceneViewport.extent(height, scale), scale);
    }
    private int inputType(String kind) {
        switch (kind) {
            case "password":
                return InputType.TYPE_CLASS_TEXT
                    | InputType.TYPE_TEXT_VARIATION_PASSWORD;
            case "email":
                return InputType.TYPE_CLASS_TEXT
                    | InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS;
            case "url":
                return InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI;
            case "tel":
                return InputType.TYPE_CLASS_PHONE;
            case "number":
                return InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL
                    | InputType.TYPE_NUMBER_FLAG_SIGNED;
            case "date":
                return InputType.TYPE_CLASS_DATETIME
                    | InputType.TYPE_DATETIME_VARIATION_DATE;
            case "time":
                return InputType.TYPE_CLASS_DATETIME
                    | InputType.TYPE_DATETIME_VARIATION_TIME;
            default:
                return InputType.TYPE_CLASS_TEXT;
        }
    }
    /* The words of HTML's inputmode, autocapitalize, autocorrect and enterkeyhint. */
    private static int keyboardHints(
        int kind, String mode, String capitals, String correct) {
        if ((kind & InputType.TYPE_MASK_CLASS) == InputType.TYPE_CLASS_TEXT
            && (kind & InputType.TYPE_MASK_VARIATION) == 0) {
            if (mode.equals("tel"))
                return InputType.TYPE_CLASS_PHONE;
            if (mode.equals("email"))
                kind |= InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS;
            else if (mode.equals("url"))
                kind |= InputType.TYPE_TEXT_VARIATION_URI;
        }
        if ((kind & InputType.TYPE_MASK_CLASS) != InputType.TYPE_CLASS_TEXT)
            return kind;
        if (capitals.equals("sentences") || capitals.equals("on"))
            kind |= InputType.TYPE_TEXT_FLAG_CAP_SENTENCES;
        else if (capitals.equals("words"))
            kind |= InputType.TYPE_TEXT_FLAG_CAP_WORDS;
        else if (capitals.equals("characters"))
            kind |= InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS;
        if (correct.equals("on"))
            kind |= InputType.TYPE_TEXT_FLAG_AUTO_CORRECT;
        else if (correct.equals("off"))
            kind |= InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        return kind;
    }
    private static int returnKey(String hint) {
        switch (hint) {
            case "enter":
                return EditorInfo.IME_ACTION_NONE;
            case "done":
                return EditorInfo.IME_ACTION_DONE;
            case "go":
                return EditorInfo.IME_ACTION_GO;
            case "next":
                return EditorInfo.IME_ACTION_NEXT;
            case "previous":
                return EditorInfo.IME_ACTION_PREVIOUS;
            case "search":
                return EditorInfo.IME_ACTION_SEARCH;
            case "send":
                return EditorInfo.IME_ACTION_SEND;
            default:
                return EditorInfo.IME_ACTION_UNSPECIFIED;
        }
    }
    // The remaining fields describe surfaces above the editor, in scene order.
    private static final int EDITOR_FIELDS = 45;

    private boolean sameEditorLayout(String[] input) {
        if (editorLayout == null || editorScale != scale || editorOffsetX != offsetX
            || editorOffsetY != offsetY)
            return false;
        // Value, caret requests and rich runs are applied independently.
        for (int i = 0; i < EDITOR_FIELDS; i++) {
            if (i != 1 && (i < 33 || i == 38 || i >= 40)
                && !input[i].equals(editorLayout[i]))
                return false;
        }
        return true;
    }

    private static final class EditorRun {
        final int[] style;
        final ArrayList<CharacterStyle> spans = new ArrayList<>();

        EditorRun(int[] style) {
            this.style = style;
        }
    }

    private static String editorRunKey(int start, int end, int[] style) {
        return start + "," + end + "," + style[2] + "," + style[3] + "," + style[4]
            + "," + style[5];
    }

    private static void editorStyle(
        Editable text, EditorRun run, CharacterStyle style, int start, int end) {
        run.spans.add(style);
        text.setSpan(style, start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
    }

    private void applyEditor(String[] input, int revision) {
        applyEditor(input, revision, false);
    }

    private void applyEditor(String[] input, int revision, boolean structural) {
        boolean tracing = Build.VERSION.SDK_INT < 29 || Trace.isEnabled();
        if (tracing)
            Trace.beginSection("ZX editor sync");
        try {
            syncEditor(input, revision, structural);
        } finally {
            if (tracing)
                Trace.endSection();
        }
    }

    private void syncEditor(String[] input, int revision, boolean structural) {
        if (!started)
            return;
        // Geometry stays current while IME edits await acknowledgment. Keep
        // stale text and selection from overwriting the local draft.
        if (editorLayer != null && input != null && focused.equals(input[0]))
            editorLayer.setOverlays(input);
        if (revision != editorRevision)
            return;
        if (input == null) {
            if (editor != null) {
                ((InputMethodManager) getSystemService(INPUT_METHOD_SERVICE))
                    .hideSoftInputFromWindow(editor.getWindowToken(), 0);
                root.removeView(editorLayer);
                editorLayer = null;
                editor = null;
                editorLayout = null;
                textPost = null;
                editorRuns.clear();
                editorBatch = editorBatchText = editorBatchSelection = editorLineBreak =
                    false;
                editorSelectionSpan = null;
                configuredType = -1;
                maximumLength = -2;
            }
            focused = "";
            return;
        }
        boolean changed = !focused.equals(input[0]);
        boolean layoutChanged = changed || !sameEditorLayout(input);
        // Creating the field can report selection (0, 0) before its text is
        // bound. Guard setup too so Enter uses the caret shown on screen.
        updating = true;
        if (editor == null) {
            editor = new EditText(this) {
                private boolean revealInsertion;
                private int revealAnchor = -1, revealCaret = -1;

                @Override
                public boolean onDragEvent(android.view.DragEvent event) {
                    String drops = option(editorOptions, "drops");
                    if (drops != null
                        && event.getAction()
                            == android.view.DragEvent.ACTION_DRAG_STARTED) {
                        boolean wanted = false;
                        for (String type : drops.split(","))
                            wanted |= !type.isEmpty()
                                && event.getClipDescription().hasMimeType(type);
                        if (!wanted)
                            return false;
                    }
                    return super.onDragEvent(event);
                }

                @Override
                public InputConnection onCreateInputConnection(EditorInfo info) {
                    InputConnection base = super.onCreateInputConnection(info);
                    if (base == null)
                        return null;
                    EditText field = this;
                    return new InputConnectionWrapper(base, false) {
                        // An outer IME batch can span several paragraphs. Finish
                        // each split after Android has placed the commit cursor,
                        // before the next operation reads or edits this field.
                        private boolean finishCommit(boolean result) {
                            if (field == editor && editorLineBreak && editorBatchText)
                                flushEditor();
                            return result;
                        }
                        @Override
                        public boolean commitText(CharSequence text, int cursor) {
                            return finishCommit(super.commitText(text, cursor));
                        }
                        @Override
                        public boolean commitText(CharSequence text, int cursor,
                            android.view.inputmethod.TextAttribute attributes) {
                            return finishCommit(
                                super.commitText(text, cursor, attributes));
                        }
                        private boolean join(int before, int after) {
                            if (field != editor || !started || updating || before != 1
                                || after != 0 || field.getSelectionStart() != 0
                                || field.getSelectionEnd() != 0 || !field.isEnabled()
                                || field.getKeyListener() == null)
                                return false;
                            flushEditor();
                            return nativeKey(BACKSPACE, "", 0, true);
                        }
                        @Override
                        public boolean sendKeyEvent(KeyEvent event) {
                            // Queuing Enter lets a synchronous delete or commit
                            // overtake the split on the same input connection.
                            int code = event.getKeyCode();
                            if (field == editor && started && !updating
                                && field.hasFocus()
                                && (code == KeyEvent.KEYCODE_DEL
                                    || code == KeyEvent.KEYCODE_ENTER
                                    || code == KeyEvent.KEYCODE_NUMPAD_ENTER)
                                && event.hasNoModifiers() && field.isEnabled()
                                && field.getKeyListener() != null)
                                return ZxActivity.this.dispatchKeyEvent(event);
                            return super.sendKeyEvent(event);
                        }
                        @Override
                        public boolean deleteSurroundingText(int before, int after) {
                            return join(before, after)
                                || super.deleteSurroundingText(before, after);
                        }
                        @Override
                        public boolean deleteSurroundingTextInCodePoints(
                            int before, int after) {
                            return join(before, after)
                                || super.deleteSurroundingTextInCodePoints(
                                    before, after);
                        }
                    };
                }

                @Override
                protected void onTextChanged(
                    CharSequence text, int start, int before, int count) {
                    super.onTextChanged(text, start, before, count);
                    revealInsertion = true;
                }

                @Override
                protected void onSelectionChanged(int start, int end) {
                    // A newline commit can replace the Editable during Android's
                    // batch. Its old selection callback can arrive after the new
                    // paragraph is focused, even when both use this same view.
                    if (editor == this
                        && (start != getSelectionStart() || end != getSelectionEnd()))
                        return;
                    super.onSelectionChanged(start, end);
                    if (start != revealAnchor || end != revealCaret) {
                        revealInsertion = true;
                        revealAnchor = start;
                        revealCaret = end;
                    }
                    if (editor == this) {
                        updateSelectionColor();
                        if (!updating && started && textChangeDepth == 0 && start >= 0
                            && end >= 0) {
                            // A frame queued before an IME selection change can
                            // otherwise restore an old caret on unchanged text.
                            editorRevision++;
                            if (editorBatch)
                                editorBatchSelection = true;
                            else
                                nativeSelection(start, end);
                        }
                    }
                }

                @Override
                public boolean onPreDraw() {
                    boolean ready = super.onPreDraw();
                    android.text.Layout layout = getLayout();
                    // A pan or a parent scroll alone must not move the text back.
                    // A content-sized block moves with its parent. A previous
                    // smaller layout may still have an internal scroll offset.
                    boolean contentFits = layout != null
                        && layout.getHeight() <= getHeight() - getCompoundPaddingTop()
                                - getCompoundPaddingBottom();
                    if ((getInputType() & InputType.TYPE_TEXT_FLAG_MULTI_LINE) != 0
                        && contentFits) {
                        if (getScrollY() != 0)
                            scrollTo(getScrollX(), 0);
                    }
                    if (!revealInsertion)
                        return ready;
                    revealInsertion = false;
                    // TextView reveals the insertion line against its full height.
                    // A scroll container can leave only part of that area visible.
                    Rect clip = getClipBounds();
                    int caret = getSelectionEnd();
                    if (isFocused() && caret >= 0 && caret == getSelectionStart()
                        && layout != null && clip != null && !clip.isEmpty()
                        && clip.height() < getHeight()
                        && (getInputType() & InputType.TYPE_TEXT_FLAG_MULTI_LINE)
                            != 0) {
                        int line = layout.getLineForOffset(caret);
                        int top = layout.getLineTop(line) + getExtendedPaddingTop();
                        int bottom =
                            layout.getLineBottom(line) + getExtendedPaddingTop();
                        if (contentFits) {
                            // A content-sized field has no internal scroll range.
                            // Reveal the measured line through its ZX parent,
                            // without measuring or laying out the text again.
                            int delta = top < clip.top
                                ? top - clip.top
                                : Math.max(0, bottom - clip.bottom);
                            int pixels = delta < 0 ? (int) Math.floor(delta / scale)
                                                   : (int) Math.ceil(delta / scale);
                            if (pixels != 0)
                                CheckedRuntime.post(() -> {
                                    runtimeEditorScroll(pixels);
                                    view.frames.request(true);
                                });
                        } else {
                            int y = Math.min(Math.max(0, top - clip.top),
                                Math.max(getScrollY(), bottom - clip.bottom));
                            if (y != getScrollY())
                                scrollTo(getScrollX(), y);
                        }
                    }
                    return ready;
                }

                @Override
                public void onBeginBatchEdit() {
                    super.onBeginBatchEdit();
                    if (editor == this)
                        editorBatch = true;
                }

                @Override
                public void onEndBatchEdit() {
                    super.onEndBatchEdit();
                    if (editor == this) {
                        editorBatch = false;
                        flushEditor();
                    }
                }
            };
            editorDefaultHighlight = editor.getHighlightColor();
            editor.setSingleLine(true);
            editor.setBackground(null);
            editor.setHintTextColor(Color.TRANSPARENT);
            // The action of the keyboard's return key can arrive without a hardware
            // Enter event.
            editor.setOnEditorActionListener((field, action, event) -> {
                boolean multilineEnter =
                    (action == EditorInfo.IME_ACTION_NONE
                        || action == EditorInfo.IME_ACTION_UNSPECIFIED)
                    && (field.getInputType() & InputType.TYPE_TEXT_FLAG_MULTI_LINE)
                        != 0;
                if (event != null
                    || (!multilineEnter && action < EditorInfo.IME_ACTION_GO)
                    || field != editor || !started || updating)
                    return false;
                flushEditor();
                boolean consumed = nativeKey(KeyInput.ENTER, "", 0, true);
                if (!consumed)
                    nativeFinishKey();
                return consumed;
            });
            editor.addTextChangedListener(new TextWatcher() {
                public void beforeTextChanged(
                    CharSequence s, int start, int count, int after) {
                    // Mixed or nested edits require a fresh snapshot at flush.
                    deletionStart = !updating && textChangeDepth == 0
                            && !editorBatchText && count > 0 && after == 0
                        ? start
                        : -1;
                    deletionEnd = start + count;
                    textChangeDepth++;
                }
                public void onTextChanged(
                    CharSequence s, int start, int before, int count) {
                    if (!updating && started && count > 0 && count <= 2) {
                        char c = s.charAt(start);
                        editorLineBreak |= count == 1
                            ? c == '\n' || c == '\r'
                            : c == '\r' && s.charAt(start + 1) == '\n';
                    }
                }
                public void afterTextChanged(Editable e) {
                    if (--textChangeDepth > 0 || editor == null
                        || e != editor.getText())
                        return;
                    if (!updating && started) {
                        if (Build.VERSION.SDK_INT >= 26)
                            view.autofill.changed(focused, e);
                        editorRevision++;
                        if (editorBatch)
                            editorBatchText = true;
                        else
                            nativeText(e, editor.getSelectionStart(),
                                editor.getSelectionEnd());
                    }
                    updateSelectionColor();
                }
            });
            editorLayer = new EditorLayer();
            if (Build.VERSION.SDK_INT >= 26)
                editor.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
            editorLayer.addView(editor);
            root.addView(editorLayer, new FrameLayout.LayoutParams(-1, -1));
        }
        if (layoutChanged)
            configureEditor(input);
        int caretToken = Integer.parseInt(input[33]);
        int caretValue = Integer.parseInt(input[34]);
        // The native layout can consume focus before this view synchronizes.
        // In that case -1 means the mapped position is already in the selection,
        // including any newly exposed Markdown delimiters.
        boolean newCaret = caretToken != appliedCaretToken;
        boolean placeCaret = newCaret && caretValue >= 0;
        appliedCaretToken = caretToken;
        int selectionToken = Integer.parseInt(input[35]);
        // A split or join can reuse both request tokens. The returned selection
        // is authoritative even when an empty join also preserves ID and text.
        if (structural)
            BaseInputConnection.removeComposingSpans(editor.getText());
        boolean placeSelection = selectionToken != appliedSelectionToken
            || (newCaret && !placeCaret)
            || (structural && !placeCaret && !input[36].equals("-1")
                && !input[37].equals("-1"));
        boolean replaceText =
            !android.text.TextUtils.equals(editor.getText(), input[1]);
        if (replaceText || changed) {
            textPost = null;
            int anchor = editor.getSelectionStart(), end = editor.getSelectionEnd();
            Editable current = editor.getText();
            if (structural && current != null) {
                // A paragraph split or join keeps this field and its keyboard.
                // TextView.setText restarts the input method, which stops a held
                // Backspace after one join and reactivates the keyboard each time.
                current.replace(0, current.length(), input[1]);
            } else {
                editor.setText(input[1]);
            }
            if (!placeCaret) {
                anchor = changed ? input[1].length()
                                 : Math.max(0, Math.min(anchor, input[1].length()));
                end = changed ? input[1].length()
                              : Math.max(0, Math.min(end, input[1].length()));
                editor.setSelection(anchor, end);
            }
        }
        if (placeSelection) {
            appliedSelectionToken = selectionToken;
            int length = editor.getText().length();
            int anchor = Math.max(0, Math.min(Integer.parseInt(input[36]), length));
            int caret = Math.max(0, Math.min(Integer.parseInt(input[37]), length));
            editor.setSelection(anchor, caret);
        }
        int caretAt = -1;
        if (placeCaret) {
            caretAt = Math.max(0, Math.min(caretValue, editor.getText().length()));
            editor.setSelection(caretAt, caretAt);
        }
        if (changed || replaceText || editorLayout == null || editorScale != scale
            || !input[39].equals(editorLayout[39])
            || (!editorRuns.isEmpty() && !input[1].equals(editorLayout[1]))) {
            styleEditor(input[39]);
        }
        if (layoutChanged) {
            positionEditor(input);
            editorScale = scale;
            editorOffsetX = offsetX;
            editorOffsetY = offsetY;
        }
        // Moving the player must not relayout EditText or reset composition.
        editorLayer.setOverlays(input);
        editorLayout = input;
        focused = input[0];
        updating = false;
        if (changed) {
            editor.requestFocus();
            InputMethodManager keyboard =
                (InputMethodManager) getSystemService(INPUT_METHOD_SERVICE);
            if (input[12].equals("none"))
                keyboard.hideSoftInputFromWindow(editor.getWindowToken(), 0);
            else
                keyboard.showSoftInput(editor, InputMethodManager.SHOW_IMPLICIT);
        }
        if (caretAt >= 0)
            nativeSelection(caretAt, caretAt);
    }

    private String editorOptions = "";
    private android.graphics.drawable.Drawable[] editorHandles;

    // The text of the last one can have any character.
    private static String option(String options, String name) {
        for (String part : options.split(";(?!.*label=)|;(?=label=)"))
            if (part.startsWith(name + "="))
                return part.substring(name.length() + 1);
        return null;
    }

    private void editorOptions(String options, int action) {
        String label = option(options, "label");
        int wanted = action
            | (option(options, "fullscreen") != null ? EditorInfo.IME_FLAG_NO_FULLSCREEN
                                                     : 0);
        if (editor.getImeOptions() != wanted)
            editor.setImeOptions(wanted);
        if (options.equals(editorOptions))
            return;
        editorOptions = options;
        editor.setImeActionLabel(label, label == null ? 0 : action);
        android.view.ActionMode.Callback none = option(options, "menu") == null
            ? null
            : new android.view.ActionMode.Callback() {
                  @Override
                  public boolean onCreateActionMode(
                      android.view.ActionMode mode, android.view.Menu menu) {
                      return false;
                  }
                  @Override
                  public boolean onPrepareActionMode(
                      android.view.ActionMode mode, android.view.Menu menu) {
                      return false;
                  }
                  @Override
                  public boolean onActionItemClicked(
                      android.view.ActionMode mode, android.view.MenuItem item) {
                      return false;
                  }
                  @Override
                  public void onDestroyActionMode(android.view.ActionMode mode) {
                  }
              };
        editor.setCustomSelectionActionModeCallback(none);
        int sdk = android.os.Build.VERSION.SDK_INT;
        if (sdk >= 23)
            editor.setCustomInsertionActionModeCallback(none);
        if (sdk >= 26) {
            String fill = String.valueOf(option(options, "autofill"));
            editor.setImportantForAutofill(fill.equals("no")
                    ? View.IMPORTANT_FOR_AUTOFILL_NO
                    : fill.equals("noExcludeDescendants")
                    ? View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS
                    : fill.equals("yes") ? View.IMPORTANT_FOR_AUTOFILL_YES
                    : fill.equals("yesExcludeDescendants")
                    ? View.IMPORTANT_FOR_AUTOFILL_YES_EXCLUDE_DESCENDANTS
                    : View.IMPORTANT_FOR_AUTOFILL_AUTO);
        }
        if (sdk >= 29)
            tintHandles(option(options, "handle"));
    }

    @android.annotation.TargetApi(29)
    private void tintHandles(String color) {
        if (editorHandles == null) {
            if (color == null)
                return;
            editorHandles = new android.graphics.drawable.Drawable[] {
                editor.getTextSelectHandle(), editor.getTextSelectHandleLeft(),
                editor.getTextSelectHandleRight()};
        }
        android.graphics.drawable.Drawable[] shown = editorHandles.clone();
        for (int i = 0; color != null && i < shown.length; i++) {
            if (shown[i] == null)
                return;
            shown[i] = shown[i].getConstantState().newDrawable().mutate();
            shown[i].setTint(Integer.parseInt(color));
        }
        editor.setTextSelectHandle(shown[0]);
        editor.setTextSelectHandleLeft(shown[1]);
        editor.setTextSelectHandleRight(shown[2]);
    }

    private void configureEditor(String[] input) {
        editor.setTextColor(argb(Integer.parseInt(input[15])));
        int selectionStyle = Integer.parseInt(input[32]);
        int selectionBackground = Integer.parseInt(input[30]);
        editor.setHighlightColor((selectionStyle & 1) != 0 ? argb(selectionBackground)
                                                           : editorDefaultHighlight);
        editorSelectionForeground = (selectionStyle & 2) != 0;
        editorSelectionColor = argb(Integer.parseInt(input[31]));
        updateSelectionColor();
        int kind = inputType(input[2]);
        if (input[11].equals("1"))
            kind = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE;
        if (input[12].equals("numeric") || input[12].equals("decimal")) {
            kind = InputType.TYPE_CLASS_NUMBER;
            if (input[12].equals("decimal"))
                kind |= InputType.TYPE_NUMBER_FLAG_DECIMAL;
            if (input[2].equals("password"))
                kind |= InputType.TYPE_NUMBER_VARIATION_PASSWORD;
        }
        kind = keyboardHints(kind, input[12], input[41], input[42]);
        editorOptions(input[44], returnKey(input[43]));
        editor.setShowSoftInputOnFocus(!input[12].equals("none"));
        if (configuredType != kind) {
            editor.setSingleLine(!input[11].equals("1"));
            editor.setInputType(kind);
            editorKeys = editor.getKeyListener();
            configuredType = kind;
        }
        boolean readonly = input[8].equals("1") || input[8].equals("true");
        KeyListener keys = readonly ? null : editorKeys;
        // Changing the listener restarts the input method, even for the same listener.
        if (editor.getKeyListener() != keys) {
            editor.setKeyListener(keys);
        }
        editor.setEnabled(!input[9].equals("1") && !input[9].equals("true"));
        int maximum = Integer.parseInt(input[10]);
        if (maximumLength != maximum) {
            editor.setFilters(maximum < 0
                    ? new InputFilter[0]
                    : new InputFilter[] {new InputFilter.LengthFilter(maximum)});
            maximumLength = maximum;
        }
        if (android.os.Build.VERSION.SDK_INT >= 26 && !input[13].isEmpty())
            editor.setAutofillHints(input[13].split(" "));
    }

    private void styleEditor(String runs) {
        // Remove only our own spans. The keyboard owns composing underlines,
        // suggestions and other transient styles on this same Editable.
        Editable styled = editor.getText();
        LinkedHashMap<String, int[]> wanted = new LinkedHashMap<>();
        int runStart = 0;
        for (String encoded : runs.split(";")) {
            if (encoded.isEmpty())
                continue;
            String[] run = encoded.split(",");
            int runEnd =
                Math.max(runStart, Math.min(Integer.parseInt(run[0]), styled.length()));
            if (runEnd > runStart) {
                int weight = Integer.parseInt(run[2]) & 0xffff;
                int[] style = {runStart, runEnd,
                    (weight == 1 || weight >= 60 ? Typeface.BOLD : 0)
                        | (Integer.parseInt(run[3]) != 0 ? Typeface.ITALIC : 0),
                    Math.round(Float.parseFloat(run[1]) * scale),
                    argb(Integer.parseInt(run[4])), Integer.parseInt(run[5])};
                wanted.put(editorRunKey(runStart, runEnd, style), style);
            }
            runStart = runEnd;
        }
        for (Iterator<EditorRun> current = editorRuns.iterator(); current.hasNext();) {
            EditorRun run = current.next();
            CharacterStyle first = run.spans.get(0);
            if (wanted.remove(editorRunKey(
                    styled.getSpanStart(first), styled.getSpanEnd(first), run.style))
                == null) {
                for (CharacterStyle span : run.spans)
                    styled.removeSpan(span);
                current.remove();
            }
        }
        for (int[] style : wanted.values()) {
            EditorRun run = new EditorRun(style);
            int start = style[0], end = style[1];
            editorStyle(styled, run, new StyleSpan(style[2]), start, end);
            editorStyle(styled, run, new AbsoluteSizeSpan(style[3]), start, end);
            editorStyle(styled, run, new ForegroundColorSpan(style[4]), start, end);
            if ((style[5] & 1) != 0)
                editorStyle(styled, run, new UnderlineSpan(), start, end);
            if ((style[5] & 2) != 0)
                editorStyle(styled, run, new StrikethroughSpan(), start, end);
            editorRuns.add(run);
        }
        updateSelectionColor();
    }

    // Keep the platform editor in layout coordinates. Map its canvas and
    // touch events as a pair, including on Android versions before API 29.
    private final class EditorLayer extends FrameLayout {
        private final Matrix forward = new Matrix(), inverse = new Matrix();
        private boolean invertible = true;
        private final Path overlays = new Path();
        private final Region overlayHits = new Region();
        private float overlayScaleX, overlayScaleY;
        private String[] overlayLayout = new String[0];

        // EditText and the GPU surface are siblings. Cut higher scene surfaces
        // out of the editor in window coordinates, before its own transform.
        // Use the same rounded paths for touch routing, including the corners.
        void setOverlays(String[] input) {
            int count = Math.max(0, input.length - EDITOR_FIELDS);
            // Most frames have no upper surface. Skip viewport work and paths.
            if (count == 0 && overlayLayout.length == 0)
                return;
            int width = view.getWidth(), height = view.getHeight();
            float sx =
                width > 0 ? (float) width / SceneViewport.extent(width, scale) : scale;
            float sy = height > 0 ? (float) height / SceneViewport.extent(height, scale)
                                  : scale;
            if (count == overlayLayout.length && overlayScaleX == sx
                && overlayScaleY == sy) {
                int i = 0;
                while (i < count && input[EDITOR_FIELDS + i].equals(overlayLayout[i]))
                    i++;
                if (i == count)
                    return;
            }
            // Do not retain the large text/IME snapshot with the geometry.
            overlayLayout =
                java.util.Arrays.copyOfRange(input, EDITOR_FIELDS, input.length);
            overlayScaleX = sx;
            overlayScaleY = sy;
            overlays.rewind();
            overlayHits.setEmpty();
            for (int i = EDITOR_FIELDS; i < input.length; i++) {
                if (input[i].isEmpty())
                    continue;
                String[] fields = input[i].split(",");
                float x = Float.parseFloat(fields[0]), y = Float.parseFloat(fields[1]);
                float w = Float.parseFloat(fields[2]), h = Float.parseFloat(fields[3]);
                if (w <= 0 || h <= 0)
                    continue;
                float[] radii = new float[8];
                for (int j = 0; j < radii.length; j++)
                    radii[j] = Float.parseFloat(fields[4 + j]);
                Path shape = new Path();
                shape.addRoundRect(x, y, x + w, y + h, radii, Path.Direction.CW);
                Matrix window = new Matrix();
                float[] values = new float[9];
                for (int j = 0; j < 6; j++)
                    values[j] = Float.parseFloat(fields[12 + j]);
                values[8] = 1;
                window.setValues(values);
                window.postScale(sx, sy);
                shape.transform(window);
                overlays.op(shape, Path.Op.UNION);
            }
            if (!overlays.isEmpty()) {
                RectF box = new RectF();
                overlays.computeBounds(box, true);
                Rect bounds = new Rect();
                box.roundOut(bounds);
                overlayHits.setPath(overlays, new Region(bounds));
            }
            invalidate();
        }

        private final int slop =
            android.view.ViewConfiguration.get(ZxActivity.this).getScaledTouchSlop();
        private float downX, downY, lastY, remainder;
        private boolean tracking, vertical, parentDrag;

        // A tall, scrolled field can extend under navigation. Clip drawing
        // and hit testing to the same viewport, retaining active gestures.
        private boolean dispatchEditorTouch(MotionEvent event) {
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN && editor != null) {
                tracking = vertical = parentDrag = false;
                Rect clip = editor.getClipBounds();
                if (clip != null
                    && !clip.contains((int) Math.floor(event.getX() - editor.getLeft()),
                        (int) Math.floor(event.getY() - editor.getTop())))
                    return false;
                tracking = event.isFromSource(InputDevice.SOURCE_TOUCHSCREEN)
                    && (event.getToolType(0) == MotionEvent.TOOL_TYPE_FINGER
                        || event.getToolType(0) == MotionEvent.TOOL_TYPE_UNKNOWN)
                    && (editor.getInputType() & InputType.TYPE_TEXT_FLAG_MULTI_LINE)
                        != 0;
                downX = event.getX();
                downY = lastY = event.getY();
                remainder = 0;
            } else if (event.getPointerCount() != 1) {
                tracking = false;
            } else if (tracking && !parentDrag && action == MotionEvent.ACTION_MOVE) {
                if (!vertical) {
                    float dx = Math.abs(event.getX() - downX);
                    float dy = Math.abs(event.getY() - downY);
                    if (event.getEventTime() - event.getDownTime()
                        >= android.view.ViewConfiguration.getLongPressTimeout())
                        tracking = false;
                    else if (Math.max(dx, dy) > slop)
                        tracking = vertical = dy > dx;
                }
                // EditText owns its internal range. Beyond either end the
                // ZX scrollport must receive the drag, without a caret tap.
                if (vertical && event.getY() != lastY) {
                    if (editor.canScrollVertically(lastY > event.getY() ? 1 : -1)) {
                        lastY = event.getY();
                    } else {
                        MotionEvent cancel = MotionEvent.obtain(event);
                        cancel.setAction(MotionEvent.ACTION_CANCEL);
                        super.dispatchTouchEvent(cancel);
                        cancel.recycle();
                        parentDrag = true;
                    }
                }
            }
            if (!parentDrag)
                return super.dispatchTouchEvent(event);
            if (tracking && action == MotionEvent.ACTION_MOVE) {
                float delta = (lastY - event.getY()) / scale + remainder;
                lastY = event.getY();
                int pixels = (int) delta;
                remainder = delta - pixels;
                if (pixels != 0)
                    CheckedRuntime.post(() -> {
                        runtimeEditorScroll(pixels);
                        view.frames.request(true);
                    });
            }
            return true;
        }

        EditorLayer() {
            super(ZxActivity.this);
            setClipChildren(false);
        }

        void setTransform(String encoded, int x, int y) {
            forward.reset();
            if (!encoded.isEmpty()) {
                String[] components = encoded.split(",");
                float[] values = new float[9];
                for (int i = 0; i < 6; i++)
                    values[i] = Float.parseFloat(components[i]);
                values[2] *= scale;
                values[5] *= scale;
                values[8] = 1;
                forward.setValues(values);
                forward.preTranslate(-x, -y);
                forward.postTranslate(x, y);
            }
            invertible = forward.invert(inverse);
            invalidate();
        }

        @Override
        protected void dispatchDraw(Canvas canvas) {
            if (!invertible)
                return;
            int saved = canvas.save();
            if (!overlays.isEmpty()) {
                if (Build.VERSION.SDK_INT >= 26)
                    canvas.clipOutPath(overlays);
                else
                    canvas.clipPath(overlays, Region.Op.DIFFERENCE);
            }
            canvas.concat(forward);
            super.dispatchDraw(canvas);
            canvas.restoreToCount(saved);
        }

        @Override
        public boolean dispatchTouchEvent(MotionEvent event) {
            if (!invertible)
                return false;
            if (event.getActionMasked() == MotionEvent.ACTION_DOWN
                && overlayHits.contains(
                    (int) Math.floor(event.getX()), (int) Math.floor(event.getY())))
                return false;
            if (forward.isIdentity())
                return dispatchEditorTouch(event);
            MotionEvent local = MotionEvent.obtain(event);
            try {
                local.transform(inverse);
                return dispatchEditorTouch(local);
            } finally {
                local.recycle();
            }
        }
    }

    private void positionEditor(String[] input) {
        editor.setHint(input[3]);
        float size = Float.parseFloat(input[17]);
        editor.setTypeface(
            fonts().face(Integer.parseInt(input[22]), Integer.parseInt(input[23])));
        editor.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, size * scale);
        editor.setIncludeFontPadding(false);
        editor.setLetterSpacing(size > 0 ? Float.parseFloat(input[24]) / size : 0);
        Paint.FontMetrics metrics = editor.getPaint().getFontMetrics();
        editor.setLineSpacing(
            Integer.parseInt(input[25]) * scale - (metrics.descent - metrics.ascent),
            1);
        editor.setPadding(Math.round(Integer.parseInt(input[21]) * scale),
            Math.round(Integer.parseInt(input[18]) * scale),
            Math.round(Integer.parseInt(input[19]) * scale),
            Math.round(Integer.parseInt(input[20]) * scale));
        // TEXT_ALIGN_* and BIDI_* of the layout. The start and end follow each
        // paragraph.
        String[] align = input[38].split(" ");
        final int[] sides = {android.view.Gravity.START,
            android.view.Gravity.CENTER_HORIZONTAL, android.view.Gravity.RIGHT,
            android.view.Gravity.LEFT, android.view.Gravity.END};
        editor.setTextDirection(align[1].equals("1") ? View.TEXT_DIRECTION_RTL
                : align[1].equals("0")               ? View.TEXT_DIRECTION_LTR
                                       : View.TEXT_DIRECTION_FIRST_STRONG_LTR);
        editor.setGravity(sides[Integer.parseInt(align[0])]
            | (input[11].equals("1") ? android.view.Gravity.TOP
                                     : android.view.Gravity.CENTER_VERTICAL));
        int x = Math.round(Integer.parseInt(input[4]) * scale + offsetX);
        int y = Math.round(Integer.parseInt(input[5]) * scale + offsetY);
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(
            Math.max(1, Math.round(Integer.parseInt(input[6]) * scale)),
            Math.max(1, Math.round(Integer.parseInt(input[7]) * scale)));
        params.leftMargin = x;
        params.topMargin = y;
        editor.setLayoutParams(params);
        editorLayer.setTransform(input[40], x, y);
        int clipX = Math.round(Integer.parseInt(input[26]) * scale),
            clipY = Math.round(Integer.parseInt(input[27]) * scale);
        editor.setClipBounds(new Rect(clipX, clipY,
            clipX + Math.round(Integer.parseInt(input[28]) * scale),
            clipY + Math.round(Integer.parseInt(input[29]) * scale)));
    }

    private final class SceneView
        extends ViewGroup implements android.view.SurfaceHolder.Callback {
        private ZxAutofill autofill;

        @Override
        public void onProvideAutofillVirtualStructure(
            android.view.ViewStructure structure, int flags) {
            if (Build.VERSION.SDK_INT >= 26)
                autofill.provide(structure);
        }

        @Override
        public void autofill(
            android.util.SparseArray<android.view.autofill.AutofillValue> values) {
            if (Build.VERSION.SDK_INT >= 26)
                autofill.fill(values);
        }
        private final android.view.SurfaceView gpuSurface =
            new android.view.SurfaceView(ZxActivity.this);
        private volatile int gpuWidth, gpuHeight;
        // How far the surface reaches beyond the scene, under the system bars.
        private volatile int gpuAbove, gpuBelow;
        private final View launchCover = new View(ZxActivity.this);
        private boolean awaitingPresentation = true;
        private final Runnable reveal = new Runnable() {
            @Override
            public void run() {
                if (!attached || !awaitingPresentation)
                    return;
                if (nativeGpuPresented(getWidth(), getHeight())) {
                    awaitingPresentation = false;
                    removeView(launchCover);
                    if (launchLayout != null) {
                        root.removeView(launchLayout);
                        launchLayout = null;
                    }
                    if (startPicture != null)
                        startPicture.end();
                    android.util.Log.i("ZXStartup",
                        "first presented viewport " + getWidth() + "x" + getHeight()
                            + " density "
                            + getResources().getDisplayMetrics().density);
                } else {
                    postOnAnimation(this);
                }
            }
        };
        final RuntimeFrames frames = new RuntimeFrames();

        final class RuntimeFrames implements Choreographer.FrameCallback {
            private Choreographer clock;
            private Handler loop;
            private final Runnable late = () -> doFrame(System.nanoTime());
            private boolean visible, pending, delayed, dirty, sync, overran;
            private boolean launchPending, yielded;
            private long interval, began;
            private int unchanged;

            void show(boolean shown, long frameInterval) {
                visible = shown;
                interval = frameInterval;
                if (shown) {
                    runtimeFrameInterval(frameInterval / 1_000_000.0);
                    wake();
                } else {
                    cancel();
                }
            }

            void request(boolean layout) {
                dirty = true;
                sync |= layout;
                wake();
            }

            // A press can leave a vsync callback pending. Once the release
            // has published pixels, capture them on the next runtime turn.
            // Keep the normal frame path for viewport, services and editor sync.
            void finishTap() {
                if (!visible || !dirty || launchPending || !pending)
                    return;
                cancel();
                pending = true;
                loop.post(late);
            }

            void wake() {
                unchanged = 0;
                if (delayed)
                    cancel();
                schedule(0);
            }

            void stop() {
                visible = false;
                cancel();
            }

            private void cancel() {
                if (pending) {
                    clock.removeFrameCallback(this);
                    loop.removeCallbacks(late);
                }
                pending = delayed = yielded = false;
            }

            private void schedule(int delay) {
                if (pending || !visible || delay < 0)
                    return;
                if (clock == null) {
                    clock = Choreographer.getInstance();
                    loop = new Handler(Looper.myLooper());
                }
                pending = true;
                delayed = delay > 0;
                if (delayed)
                    clock.postFrameCallbackDelayed(this, delay);
                // With nothing on its way to the display, an answer to a touch
                // need not wait for the next tick.
                else if (overran || System.nanoTime() - began > interval)
                    loop.post(late);
                else
                    clock.postFrameCallback(this);
            }

            @Override
            public void doFrame(long frameTimeNanos) {
                pending = delayed = false;
                if (!visible)
                    return;
                // A display callback can overtake a posted press or release.
                // Give it one turn before starting background frame work. A
                // published scene still goes straight to capture, and a burst
                // of touches cannot keep deferring the same frame.
                if (!yielded && !dirty && !launchPending && runtimeTouchWaiting()) {
                    pending = yielded = true;
                    loop.post(late);
                    return;
                }
                yielded = false;
                began = System.nanoTime();
                int width = gpuWidth, height = gpuHeight;
                int above = gpuAbove, below = gpuBelow;
                if (width <= 0 || height <= 0) {
                    schedule(0);
                    return;
                }
                // Use one measured, inset size for both layout and GPU capture,
                // even when this callback races a UI-thread resize delivery.
                float density = getResources().getDisplayMetrics().density;
                runtimeViewport(SceneViewport.extent(width, density),
                    SceneViewport.extent(height, density), density);
                // Input has already published this scene. Submit it to the
                // independent GPU worker before callbacks, async work or GC
                // can delay presentation. A subsequent frame change still
                // gets its own capture below.
                // A custom launch layout still owns input. Publish the first scene
                // once, after startup callbacks restore the local selection.
                boolean inputCapture = dirty && !launchPending;
                int background =
                    inputCapture ? nativeGpuCapture(width, height, above, below) : -1;
                dirty = false;
                int change = advanceFrame(frameTimeNanos / 1_000_000.0);
                boolean capture = launchPending || dirty || change != 0;
                launchPending = false;
                boolean layout = sync || (change != 0 && change != FRAME_PIXELS);
                dirty = sync = false;
                if (capture)
                    background = nativeGpuCapture(width, height, above, below);
                if (inputCapture || capture)
                    unchanged = 0;
                else if (unchanged < Integer.MAX_VALUE)
                    unchanged++;
                // Visible playback may wait only on proved runtime deadlines,
                // never on the ordinary unchanged-frame polling heuristic.
                int delay = playbackEnabled || pictureVisible
                    ? runtimeFrameDeadline()
                    : runtimeFrameDelay(unchanged);
                if (background != -1 || layout)
                    placeNativeViews();
                if (background != -1 || layout) {
                    int capturedBackground = background;
                    String[] input = layout ? runtimeInput() : null;
                    String[] fields = layout && Build.VERSION.SDK_INT >= 26
                        ? runtimeAutofill()
                        : null;
                    int revision = textRevision;
                    runOnUiThread(() -> {
                        if (!started)
                            return;
                        if (capturedBackground != -1)
                            updateSystemBars(capturedBackground);
                        if (layout) {
                            applyEditor(input, revision);
                            // Fields from before the latest edit are out of date.
                            // The edit brings its own frame.
                            notifySceneChanged(
                                revision == editorRevision ? fields : null);
                        }
                    });
                }
                showSelection();
                overran = System.nanoTime() - frameTimeNanos > interval;
                schedule(delay);
            }
        }

        private String[] shownViews;
        // Views of the system follow the scene that was just submitted.
        private void placeNativeViews() {
            String[] views = runtimeNativeViews();
            if (java.util.Arrays.equals(views, shownViews))
                return;
            shownViews = views;
            runOnUiThread(() -> {
                if (started || starting)
                    nativeViews.show(views);
            });
        }

        private int[] shownEnds;
        // The handles follow the text, also while it scrolls.
        private void showSelection() {
            int[] ends = runtimeTextEnds();
            if (java.util.Arrays.equals(ends, shownEnds))
                return;
            shownEnds = ends;
            post(() -> selection.show(ends, scale, offsetX, offsetY));
        }

        private final TextSelection selection =
            new TextSelection(this, new TextSelection.Text() {
                @Override
                public void grip(boolean last, int x, int y, boolean taken) {
                    runtimeTextGrip(last, x, y, taken);
                    frames.request(true);
                }
                @Override
                public void all() {
                    runtimeTextAll();
                    frames.request(true);
                }
                @Override
                public void clear() {
                    runtimeTextClear();
                    frames.request(true);
                }
                @Override
                public String selected() {
                    return runtimeTextSelected();
                }
            });

        private boolean attached;
        // While the program starts, these commands wait behind it. The first frame
        // then does not depend on the UI thread, which is drawing the window.
        private void updateVisibility() {
            if (!started && !starting)
                return;
            boolean shown = attached && getWindowVisibility() == VISIBLE;
            long interval = shown ? (long) (1e9 / getDisplay().getRefreshRate()) : 0;
            CheckedRuntime.post(() -> frames.show(shown, interval));
        }
        private void requestCapture() {
            if (started || starting)
                CheckedRuntime.post(() -> frames.request(false));
        }

        @Override
        public void surfaceCreated(android.view.SurfaceHolder holder) {
            nativeGpuSurface(holder.getSurface());
            requestCapture();
        }
        @Override
        public void surfaceChanged(
            android.view.SurfaceHolder holder, int format, int width, int height) {
            requestCapture();
        }
        @Override
        public void surfaceDestroyed(android.view.SurfaceHolder holder) {
            nativeGpuSurface(null);
        }

        SceneView() {
            super(ZxActivity.this);
            if (Build.VERSION.SDK_INT >= 26) {
                setImportantForAutofill(IMPORTANT_FOR_AUTOFILL_YES);
                autofill = new ZxAutofill(this, (id, value) -> {
                    editorRevision++;
                    textPost = null;
                    CheckedRuntime.call(() -> runtimeAutofillValue(id, value));
                    applyEditor(CheckedRuntime.call(ZxActivity.this::runtimeInput),
                        editorRevision);
                    CheckedRuntime.post(() -> frames.request(true));
                });
            }
            setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_YES);
            gpuSurface.getHolder().addCallback(this);
            gpuSurface.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
            addView(gpuSurface);
            setClipChildren(false);
            android.content.res.TypedArray launch =
                obtainStyledAttributes(new int[] {android.R.attr.windowBackground});
            launchCover.setBackground(launch.getDrawable(0));
            launch.recycle();
            launchCover.setImportantForAccessibility(IMPORTANT_FOR_ACCESSIBILITY_NO);
            addView(launchCover);
        }

        @Override
        protected void onLayout(
            boolean changed, int left, int top, int right, int bottom) {
            gpuWidth = right - left;
            gpuHeight = bottom - top;
            gpuAbove = reachAbove;
            gpuBelow = reachBelow;
            gpuSurface.layout(0, -gpuAbove, gpuWidth, gpuHeight + gpuBelow);
            launchCover.layout(0, 0, gpuWidth, gpuHeight);
            selection.layout();
        }

        @Override
        protected void onAttachedToWindow() {
            super.onAttachedToWindow();
            attached = true;
            if (awaitingPresentation)
                postOnAnimation(reveal);
            updateVisibility();
        }

        @Override
        protected void onDetachedFromWindow() {
            attached = false;
            removeCallbacks(reveal);
            updateVisibility();
            super.onDetachedFromWindow();
        }

        @Override
        protected void onWindowVisibilityChanged(int visibility) {
            super.onWindowVisibilityChanged(visibility);
            if (visibility == VISIBLE && started) {
                requestFrame();
            }
            updateVisibility();
        }

        // The native tree may temporarily lose its focused node when another
        // activity covers the surface. Never restore by position alone.
        private int readerId, pausedId;
        private String readerResource, pausedResource;

        private void rememberReaderFocus() {
            pausedId = readerId;
            pausedResource = readerResource;
        }

        private void restoreReaderFocus() {
            if (!started || !resumed || !hasWindowFocus() || pausedResource == null)
                return;
            String expected = pausedResource;
            pausedResource = null;
            if (!accessibilityEnabled())
                return;
            AccessibilityNodeInfo node = provider.createAccessibilityNodeInfo(pausedId);
            if (node == null)
                return;
            try {
                if (node.isVisibleToUser() && node.isEnabled() && node.isFocusable()
                    && expected.equals(node.getViewIdResourceName())
                    && !node.isAccessibilityFocused())
                    provider.performAction(pausedId,
                        AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS, null);
            } finally {
                node.recycle();
            }
        }

        private final AccessibilityNodeProvider provider =
            new AccessibilityNodeProvider() {
                private int accessibilityFocus = HOST_VIEW_ID;

                @Override
                public AccessibilityNodeInfo findFocus(int focus) {
                    if (focus != AccessibilityNodeInfo.FOCUS_ACCESSIBILITY
                        || accessibilityFocus == HOST_VIEW_ID)
                        return null;
                    AccessibilityNodeInfo node =
                        createAccessibilityNodeInfo(accessibilityFocus);
                    if (node != null && node.isAccessibilityFocused())
                        return node;
                    if (node != null)
                        node.recycle();
                    accessibilityFocus = HOST_VIEW_ID;
                    return null;
                }

                private void announceFocus(
                    int id, AccessibilityNodeInfo node, int type) {
                    if (!accessibilityEnabled() || getParent() == null)
                        return;
                    AccessibilityEvent event = AccessibilityEvent.obtain(type);
                    event.setPackageName(getPackageName());
                    event.setClassName(node.getClassName());
                    event.setEnabled(node.isEnabled());
                    event.setContentDescription(node.getContentDescription());
                    event.setSource(SceneView.this, id);
                    getParent().requestSendAccessibilityEvent(SceneView.this, event);
                }

                /** Sends an event of TYPE for the element with the id NAME. */
                private boolean tellOf(String name, int type) {
                    java.util.ArrayDeque<Integer> next = new java.util.ArrayDeque<>();
                    next.add(0);
                    while (!next.isEmpty()) {
                        int at = next.remove();
                        String[] data = nativeNode(at);
                        if (data == null)
                            continue;
                        if (data[8].equals(name)) {
                            int id = at == 0 ? HOST_VIEW_ID : at;
                            AccessibilityNodeInfo node =
                                createAccessibilityNodeInfo(id);
                            announceFocus(id, node, type);
                            node.recycle();
                            return true;
                        }
                        for (String child : data[4].split(","))
                            if (!child.isEmpty())
                                next.add(Integer.parseInt(child));
                    }
                    return false;
                }

                // Subtree updates alone do not tell a screen reader which virtual
                // control to speak. Dispatch only transitions the runtime accepted.
                private boolean changeFocus(int id, int action) {
                    if (id == HOST_VIEW_ID)
                        return false;
                    boolean acquire =
                        action == AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS;
                    AccessibilityNodeInfo node = createAccessibilityNodeInfo(id);
                    if (node == null)
                        return false;
                    AccessibilityNodeInfo old = null;
                    try {
                        if (!node.isFocusable()
                            || node.isAccessibilityFocused() == acquire)
                            return false;
                        if (acquire)
                            old = findFocus(AccessibilityNodeInfo.FOCUS_ACCESSIBILITY);
                        if (!nativeAction(id, action))
                            return false;
                        int previous = accessibilityFocus;
                        accessibilityFocus = acquire ? id : HOST_VIEW_ID;
                        readerId = accessibilityFocus;
                        readerResource = acquire ? node.getViewIdResourceName() : null;
                        if (resumed)
                            pausedResource = null;
                        if (old != null)
                            announceFocus(previous, old,
                                AccessibilityEvent
                                    .TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                        announceFocus(id, node,
                            acquire ? AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUSED
                                    : AccessibilityEvent
                                          .TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                        return true;
                    } finally {
                        if (old != null)
                            old.recycle();
                        node.recycle();
                    }
                }

                @Override
                public AccessibilityNodeInfo createAccessibilityNodeInfo(int id) {
                    boolean host = id == HOST_VIEW_ID;
                    String[] data = started ? nativeNode(host ? 0 : id) : null;
                    if (data == null)
                        return null;
                    AccessibilityNodeInfo info =
                        AccessibilityNodeInfo.obtain(SceneView.this, id);
                    info.setPackageName(getPackageName());
                    info.setSource(SceneView.this, id);
                    int parent = Integer.parseInt(data[7]);
                    if (host)
                        info.setParent(root);
                    else if (parent <= 0)
                        info.setParent(SceneView.this);
                    else
                        info.setParent(SceneView.this, parent);
                    for (String child : data[4].split(","))
                        if (!child.isEmpty())
                            info.addChild(SceneView.this, Integer.parseInt(child));
                    String role = data[1];
                    int flags = Integer.parseInt(data[5]);
                    info.setClassName(role.equals("button") || role.equals("link")
                                || role.equals("menuitem")
                            ? "android.widget.Button"
                            : role.equals("textbox")  ? "android.widget.EditText"
                            : role.equals("combobox") ? "android.widget.Spinner"
                            : role.equals("checkbox") || role.equals("menuitemcheckbox")
                            ? "android.widget.CheckBox"
                            : role.equals("radio") || role.equals("menuitemradio")
                            ? "android.widget.RadioButton"
                            : role.equals("switch") ? "android.widget.Switch"
                            : role.equals("slider") ? "android.widget.SeekBar"
                            : role.equals("progressbar") || role.equals("meter")
                            ? "android.widget.ProgressBar"
                            : role.equals("option") ? "android.widget.CheckedTextView"
                            : role.equals("text") || role.equals("heading")
                            ? "android.widget.TextView"
                            : (flags & (32768 | 65536)) == 0 ? "android.view.View"
                            : (flags & 131072) != 0
                            ? "android.widget.ScrollView"
                            : "android.widget.HorizontalScrollView");
                    info.setText(role.equals("textbox") || role.equals("combobox")
                            ? data[2]
                            : data[0]);
                    boolean valueRole = role.equals("combobox")
                        || role.equals("progressbar") || role.equals("meter")
                        || role.equals("slider");
                    String description = valueRole && !data[2].isEmpty()
                        ? (data[0].isEmpty() ? data[2] : data[0] + ", " + data[2])
                        : data[0];
                    if ((flags & 16384) != 0)
                        description += description.isEmpty() ? "busy" : ", busy";
                    info.setContentDescription(description);
                    if (Build.VERSION.SDK_INT >= 28 && !data[13].isEmpty())
                        info.setTooltipText(data[13]);
                    if (!data[8].isEmpty())
                        info.setViewIdResourceName(getPackageName() + ":id/" + data[8]);
                    info.setEnabled((flags & 1) == 0);
                    if ((flags & 2048) != 0) {
                        float min = Float.parseFloat(data[9]),
                              max = Float.parseFloat(data[10]),
                              now = Float.parseFloat(data[11]);
                        if (!Float.isInfinite(min) && !Float.isInfinite(max)
                            && !Float.isInfinite(now))
                            info.setRangeInfo(AccessibilityNodeInfo.RangeInfo.obtain(
                                AccessibilityNodeInfo.RangeInfo.RANGE_TYPE_FLOAT, min,
                                max, now));
                        if (info.isEnabled() && role.equals("slider")) {
                            info.addAction(AccessibilityNodeInfo.ACTION_SCROLL_FORWARD);
                            info.addAction(
                                AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD);
                            if (android.os.Build.VERSION.SDK_INT >= 24
                                && info.getRangeInfo() != null)
                                info.addAction(AccessibilityNodeInfo.AccessibilityAction
                                        .ACTION_SET_PROGRESS);
                        }
                    }
                    info.setScrollable((flags & (32768 | 65536)) != 0);
                    if ((flags & 32768) != 0)
                        info.addAction(AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD);
                    if ((flags & 65536) != 0)
                        info.addAction(AccessibilityNodeInfo.ACTION_SCROLL_FORWARD);
                    info.setCheckable(role.equals("checkbox") || role.equals("radio")
                        || role.equals("switch") || role.equals("menuitemcheckbox")
                        || role.equals("menuitemradio") || (flags & 524288) != 0);
                    info.setCanOpenPopup(
                        !data[12].isEmpty() && !data[12].equals("false"));
                    CheckedState.apply(info, flags);
                    info.setSelected((flags & 8) != 0);
                    info.setClickable((flags & 256) != 0 || role.equals("textbox"));
                    info.setFocusable((flags & 128) != 0);
                    info.setPassword((flags & 262144) != 0);
                    info.setEditable(role.equals("textbox") && (flags & 32) == 0);
                    info.setAccessibilityFocused(!host && (flags & 64) != 0);
                    if (info.isClickable())
                        info.addAction(AccessibilityNodeInfo.ACTION_CLICK);
                    if (!host && info.isFocusable())
                        info.addAction(info.isAccessibilityFocused()
                                ? AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS
                                : AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS);
                    // Add declared actions last so their labels replace default labels.
                    for (int i = 14; i + 1 < data.length; i += 2) {
                        if (data[i] == null)
                            continue;
                        int action = Integer.parseInt(data[i]);
                        if (action == AccessibilityNodeInfo.ACTION_CLICK)
                            info.setClickable(true);
                        if (action == AccessibilityNodeInfo.ACTION_LONG_CLICK)
                            info.setLongClickable(true);
                        info.addAction(new AccessibilityNodeInfo.AccessibilityAction(
                            action, data[i + 1]));
                    }
                    String[] xywh = data[6].split(",");
                    int x = Math.round(Integer.parseInt(xywh[0]) * scale + offsetX);
                    int y = Math.round(Integer.parseInt(xywh[1]) * scale + offsetY);
                    int w = Math.round(Integer.parseInt(xywh[2]) * scale);
                    int h = Math.round(Integer.parseInt(xywh[3]) * scale);
                    Rect bounds = new Rect(x, y, x + w, y + h);
                    info.setBoundsInParent(bounds);
                    int[] origin = new int[2];
                    getLocationOnScreen(origin);
                    bounds.offset(origin[0], origin[1]);
                    info.setBoundsInScreen(bounds);
                    Rect visible = new Rect();
                    info.setVisibleToUser(!bounds.isEmpty() && isShown()
                        && getGlobalVisibleRect(visible)
                        && Rect.intersects(bounds, visible));
                    return info;
                }
                @Override
                public boolean performAction(int id, int action, Bundle arguments) {
                    // Not from a reader: a module of the program has an event for it.
                    if (started && arguments != null
                        && arguments.containsKey("ziran.event"))
                        return tellOf(arguments.getString("ziran.element"),
                            arguments.getInt("ziran.event"));
                    if (started
                        && (action == AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS
                            || action
                                == AccessibilityNodeInfo
                                    .ACTION_CLEAR_ACCESSIBILITY_FOCUS))
                        return changeFocus(id, action);
                    if (started
                        && (action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD
                            || action == AccessibilityNodeInfo.ACTION_SCROLL_BACKWARD))
                        return nativeRange(id, 0,
                            action == AccessibilityNodeInfo.ACTION_SCROLL_FORWARD ? 1
                                                                                  : -1);
                    if (started && android.os.Build.VERSION.SDK_INT >= 24
                        && action
                            == AccessibilityNodeInfo.AccessibilityAction
                                .ACTION_SET_PROGRESS.getId()
                        && arguments != null
                        && arguments.containsKey(
                            AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE))
                        return nativeRange(id,
                            arguments.getFloat(
                                AccessibilityNodeInfo.ACTION_ARGUMENT_PROGRESS_VALUE),
                            0);
                    return started && nativeAction(id == HOST_VIEW_ID ? 0 : id, action);
                }
            };
        @Override
        public AccessibilityNodeProvider getAccessibilityNodeProvider() {
            return provider;
        }
        @Override
        protected void onSizeChanged(int w, int h, int oldw, int oldh) {
            // Layout can draw before the posted frame callback runs. Apply the
            // measured viewport and density together before that first draw.
            if (started)
                updateTransform(w, h);
            requestFrame();
        }
        @Override
        protected void dispatchDraw(Canvas canvas) {
            super.dispatchDraw(canvas);
            if (started) {
                if (!iconsScheduled) {
                    iconsScheduled = true;
                    post(prepareIcons);
                }
            }
        }
        private final class Gesture {
            private boolean captured, watched, multiple, dragging, selecting, menu;
            private int finger;
            private float startX, lastX, startY, lastY;
            // Sub-pixel scroll motion carries across deliveries instead of
            // being rounded away in each one.
            private float leftX, leftY;

            // `from` is the first sample outside the touch slop, even when
            // later moves have been coalesced before reaching the runtime.
            private void drag(
                int x, int y, float touchX, float touchY, float density, float[] from) {
                if (from != null && !dragging && !selecting) {
                    float dx = from[0] - startX, dy = from[1] - startY;
                    // A pressed row gives the finger to its list.
                    if (captured)
                        captured = !runtimePointerYield(
                            x, y, (int) (dx / density), (int) (dy / density));
                    dragging = !captured;
                    // Ignore only the distance inside the slop box. The first
                    // sample beyond it can be the lift at the end of a swipe.
                    float fraction = touchSlop / Math.max(Math.abs(dx), Math.abs(dy));
                    lastX = startX + fraction * dx;
                    lastY = startY + fraction * dy;
                }
                if (selecting) {
                    if (from != null)
                        runtimeTextPull(x, y);
                } else if (dragging) {
                    float dx = (lastX - touchX) / density + leftX;
                    float dy = (lastY - touchY) / density + leftY;
                    if ((int) dx != 0 || (int) dy != 0) {
                        runtimePan((int) dx, (int) dy, finger,
                            touchX + (dx - (int) dx) * density,
                            touchY + (dy - (int) dy) * density);
                        // Contents at their end show it without moving.
                        frames.wake();
                    }
                    leftX = dx - (int) dx;
                    leftY = dy - (int) dy;
                }
                lastX = touchX;
                lastY = touchY;
            }

            // The finger rests long enough to open the menu of what it touches,
            // or to select a word of its text.
            void hold(int x, int y) {
                if (dragging || multiple)
                    return;
                if (runtimeTouchMenu(x, y)) {
                    menu = true;
                    runtimePointer(3, x, y, 0, MotionEvent.TOOL_TYPE_FINGER);
                    captured = watched = false;
                    frames.request(true);
                    return;
                }
                if (!runtimeTextHold(x, y))
                    return;
                selecting = true;
                frames.request(true);
                post(() -> {
                    selection.begin();
                    selection.busy();
                });
            }

            void touch(int gesture, int action, int x, int y, int modifiers, int tool,
                int changed, float[] contacts, float touchX, float touchY,
                float density, float[] from, float[] speed, int slowest) {
                int count = contacts.length / 3;
                finger = gesture;
                if (action == MotionEvent.ACTION_DOWN)
                    multiple = selecting = menu = false;
                else if (menu)
                    return; // The lift must not press the new menu.
                else if (selecting
                    && (action == MotionEvent.ACTION_UP
                        || action == MotionEvent.ACTION_CANCEL))
                    post(selection::rest);
                if (captured && count > 1)
                    multiple = true;
                if (captured && multiple) {
                    runtimeContacts(action, changed, count, contacts, modifiers);
                    if (action == MotionEvent.ACTION_CANCEL
                        || action == MotionEvent.ACTION_UP) {
                        multiple = false;
                        captured = false;
                    }
                    return;
                }
                if (action == MotionEvent.ACTION_DOWN) {
                    startX = lastX = touchX;
                    startY = lastY = touchY;
                    leftX = leftY = 0;
                    // A touch on gliding contents holds them and is no press.
                    dragging = runtimePanTouch(x, y, finger, touchX, touchY);
                    int taken = dragging ? 0 : runtimePointer(0, x, y, modifiers, tool);
                    captured = taken == 1;
                    watched = taken == 2;
                    if (captured)
                        frames.wake();
                } else if (action == MotionEvent.ACTION_MOVE) {
                    drag(x, y, touchX, touchY, density, from);
                    if (captured || watched)
                        runtimePointer(captured ? 1 : 5, x, y, modifiers, tool);
                } else if (action == MotionEvent.ACTION_UP) {
                    // The last move can be missing; after a drag it is no tap.
                    drag(x, y, touchX, touchY, density, from);
                    if (!captured && !dragging && (!selecting || from == null))
                        runtimeTap(x, y, modifiers);
                    else {
                        if (dragging) {
                            runtimePanEnd(-speed[0], -speed[1], slowest, density);
                            frames.wake();
                        }
                        runtimePointer(2, x, y, modifiers, tool);
                    }
                    if (!dragging && !selecting && from == null)
                        frames.finishTap();
                    captured = false;
                } else if (action == MotionEvent.ACTION_CANCEL) {
                    if (dragging)
                        runtimePanEnd(0, 0, slowest, density);
                    runtimePointer(3, x, y, modifiers, tool);
                    captured = false;
                }
            }
        }
        private final Gesture gesture = new Gesture();
        // The newest move that waits for the runtime. Each gesture has its own, so that
        // no move passes the lift or the press before it.
        private AtomicReference<Runnable> queuedMove = new AtomicReference<>();
        private final AtomicReference<Runnable> queuedHover = new AtomicReference<>();
        @Override
        public boolean onTouchEvent(MotionEvent event) {
            if (!started)
                return false;
            int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                int buttons = event.getButtonState();
                // Android also sends a touch sequence for a non-primary mouse press.
                nonPrimaryMouseGesture =
                    event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE && buttons != 0
                    && (buttons & MotionEvent.BUTTON_PRIMARY) == 0;
            }
            if (nonPrimaryMouseGesture) {
                if (action == MotionEvent.ACTION_UP
                    || action == MotionEvent.ACTION_CANCEL)
                    nonPrimaryMouseGesture = false;
                return true;
            }
            float density = scale, left = offsetX, top = offsetY;
            int x = SceneViewport.hit(event.getX() - left, getWidth(), density),
                y = SceneViewport.hit(event.getY() - top, getHeight(), density);
            int modifiers = KeyInput.modifiers(event.getMetaState());
            int tool = event.getToolType(0);
            // Android can report a touchscreen gesture without a tool type.
            if (action == MotionEvent.ACTION_DOWN
                && tool == MotionEvent.TOOL_TYPE_UNKNOWN
                && event.isFromSource(InputDevice.SOURCE_TOUCHSCREEN))
                tool = MotionEvent.TOOL_TYPE_FINGER;
            int count = event.getPointerCount();
            float[] contacts = new float[3 * count];
            for (int i = 0; i < count; i++) {
                contacts[3 * i] = event.getPointerId(i);
                contacts[3 * i + 1] = (event.getX(i) - left) / density;
                contacts[3 * i + 2] = (event.getY(i) - top) / density;
            }
            int changed = event.getActionIndex(), pointerTool = tool;
            float touchX = event.getX(), touchY = event.getY();
            float[] speed = speed(event, action);
            if (action == MotionEvent.ACTION_DOWN) {
                // Deliver the first drag sample without waiting for Android's
                // next input batch. queuedMove still coalesces runtime work.
                if (tool == MotionEvent.TOOL_TYPE_FINGER)
                    requestUnbufferedDispatch(event);
                pressX = touchX;
                pressY = touchY;
                dragFrom = null;
            } else if (dragFrom == null && outsideTap(touchX, touchY))
                dragFrom = new float[] {touchX, touchY};
            float[] from = dragFrom;
            if (action == MotionEvent.ACTION_DOWN
                && tool == MotionEvent.TOOL_TYPE_FINGER) {
                hold = () -> CheckedRuntime.post(() -> gesture.hold(x, y));
                postDelayed(hold, android.view.ViewConfiguration.getLongPressTimeout());
            } else if (hold != null
                && (action != MotionEvent.ACTION_MOVE || from != null)) {
                removeCallbacks(hold);
                hold = null;
            }
            long time = event.getEventTime();
            if (action == MotionEvent.ACTION_DOWN)
                gestures++;
            int number = gestures;
            // With a second finger the program decides alone.
            boolean released = count > 1 || action == MotionEvent.ACTION_UP
                || action == MotionEvent.ACTION_CANCEL;
            nativeFinger(number, released, touchX, touchY, time, -speed[0], -speed[1],
                slowestFling);
            Runnable touch = () -> {
                // A press meets moving views where they were visible.
                if (action != MotionEvent.ACTION_MOVE)
                    runtimePressTime(time);
                gesture.touch(number, action, x, y, modifiers, pointerTool, changed,
                    contacts, touchX, touchY, density, from, speed, slowestFling);
            };
            if (InputTiming.ENABLED && action == MotionEvent.ACTION_UP)
                touch = InputTiming.wrap(touch, event.getEventTime(),
                    ZxActivity.this::runtimeInputTimingBegin,
                    ZxActivity.this::runtimeInputTimingEnd);
            AtomicReference<Runnable> move = queuedMove;
            if (action != MotionEvent.ACTION_MOVE) {
                queuedMove = new AtomicReference<>();
                // Work done ahead makes way for it.
                nativeTouchWaiting(action == MotionEvent.ACTION_DOWN ? time : 0);
                CheckedRuntime.post(touch);
            } else if (move.getAndSet(touch) == null)
                CheckedRuntime.post(() -> move.getAndSet(null).run());
            return true;
        }
        @Override
        public boolean onGenericMotionEvent(MotionEvent event) {
            if (started && android.os.Build.VERSION.SDK_INT >= 23
                && event.getActionMasked() == MotionEvent.ACTION_BUTTON_PRESS
                && event.getToolType(0) == MotionEvent.TOOL_TYPE_MOUSE
                && event.getActionButton() == MotionEvent.BUTTON_SECONDARY) {
                nativeContextMenu(
                    SceneViewport.hit(event.getX() - offsetX, getWidth(), scale),
                    SceneViewport.hit(event.getY() - offsetY, getHeight(), scale),
                    KeyInput.modifiers(event.getMetaState()));
                return true;
            }
            return super.onGenericMotionEvent(event);
        }
        @Override
        public boolean onHoverEvent(MotionEvent event) {
            if (started) {
                int kind =
                    event.getActionMasked() == MotionEvent.ACTION_HOVER_EXIT ? 4 : 1;
                int x = SceneViewport.hit(event.getX() - offsetX, getWidth(), scale),
                    y = SceneViewport.hit(event.getY() - offsetY, getHeight(), scale);
                int modifiers = KeyInput.modifiers(event.getMetaState());
                int tool = event.getToolType(0);
                Runnable hover = () -> runtimePointer(kind, x, y, modifiers, tool);
                if (kind != 1)
                    CheckedRuntime.post(hover);
                else if (queuedHover.getAndSet(hover) == null)
                    CheckedRuntime.post(() -> queuedHover.getAndSet(null).run());
            }
            return true;
        }
        private VelocityTracker velocity;
        private float pressX, pressY;
        private float[] dragFrom;
        private Runnable hold;
        private final int slowestFling =
            android.view.ViewConfiguration.get(ZxActivity.this)
                .getScaledMinimumFlingVelocity();
        private final int fastestFling =
            android.view.ViewConfiguration.get(ZxActivity.this)
                .getScaledMaximumFlingVelocity();
        // Android may supply only the first part of a flick before ACTION_UP.
        // Keep the furthest sample, including batched moves, to distinguish a
        // sparse release from lifting a finger that has already stopped.
        private float furthestX, furthestY;
        private boolean singleFinger;
        private void noteMove(float x, float y) {
            float dx = x - pressX, dy = y - pressY;
            if (Math.abs(dx) > Math.abs(furthestX))
                furthestX = dx;
            if (Math.abs(dy) > Math.abs(furthestY))
                furthestY = dy;
        }
        private boolean sparseLift(float dx, float dy) {
            if (!singleFinger)
                return false;
            float moved = Math.max(Math.abs(furthestX), Math.abs(furthestY));
            if (moved <= touchSlop)
                return true;
            // Only infer motion if most of the travel is new at lift and
            // continues in the direction of the earlier drag.
            return Math.max(Math.abs(dx), Math.abs(dy)) > 2 * moved
                && dx * furthestX + dy * furthestY > 0;
        }
        // Shared by queued presses and moves. Only lifts carry their own velocity.
        private final float[] noSpeed = new float[2];
        private boolean outsideTap(float x, float y) {
            return Math.abs(x - pressX) > touchSlop || Math.abs(y - pressY) > touchSlop;
        }
        // How fast the finger moves when it lifts, in display pixels a second.
        private float[] speed(MotionEvent event, int action) {
            float[] speed = action == MotionEvent.ACTION_UP ? new float[2] : noSpeed;
            if (action == MotionEvent.ACTION_DOWN) {
                if (velocity != null)
                    velocity.recycle();
                velocity = VelocityTracker.obtain();
                furthestX = furthestY = 0;
                singleFinger = true;
            } else if (action != MotionEvent.ACTION_MOVE
                && action != MotionEvent.ACTION_UP) {
                singleFinger = false;
            } else if (singleFinger
                && event.getEventTime() - event.getDownTime() <= 100) {
                for (int i = 0; i < event.getHistorySize(); i++)
                    noteMove(event.getHistoricalX(i), event.getHistoricalY(i));
                if (action == MotionEvent.ACTION_MOVE)
                    noteMove(event.getX(), event.getY());
            }
            if (velocity == null)
                return speed;
            velocity.addMovement(event);
            if (action == MotionEvent.ACTION_UP) {
                velocity.computeCurrentVelocity(1000, fastestFling);
                speed[0] = velocity.getXVelocity();
                speed[1] = velocity.getYVelocity();
                if (speed[0] == 0 && speed[1] == 0) {
                    long ms = event.getEventTime() - event.getDownTime();
                    float dx = event.getX() - pressX, dy = event.getY() - pressY;
                    // Limit the estimate to a short flick outside the tap area.
                    if (ms > 0 && ms <= 100
                        && Math.max(Math.abs(dx), Math.abs(dy)) > touchSlop
                        && sparseLift(dx, dy)) {
                        speed[0] = Math.max(
                            -fastestFling, Math.min(fastestFling, dx * 1000 / ms));
                        speed[1] = Math.max(
                            -fastestFling, Math.min(fastestFling, dy * 1000 / ms));
                    }
                }
            }
            if (action == MotionEvent.ACTION_UP
                || action == MotionEvent.ACTION_CANCEL) {
                velocity.recycle();
                velocity = null;
            }
            return speed;
        }
        private final int touchSlop =
            android.view.ViewConfiguration.get(ZxActivity.this).getScaledTouchSlop();
        private boolean nonPrimaryMouseGesture;
        private int gestures;
    }
}
