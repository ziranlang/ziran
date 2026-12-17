package com.ziran.app;

import android.content.Intent;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.ParcelFileDescriptor;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.channels.FileChannel;
import java.nio.charset.StandardCharsets;

/**
 * The activity owns one document. Opening another tears down all previous host state.
 */
public final class RunnerActivity extends ZxActivity {
    private native String[] runtimeExports();
    private String[] nativeExports() {
        return CheckedRuntime.call(this::runtimeExports);
    }
    private native boolean runtimeStep(String name, String arguments);
    private boolean nativeStep(String name, String arguments) {
        return CheckedRuntime.call(() -> runtimeStep(name, arguments));
    }
    private LinearLayout panel;
    private TextView output;
    private Button call;
    private boolean active;
    private final Runnable next = () -> step(null, null);

    @Override
    void openProgram(Bundle state) {
        panel = new LinearLayout(this);
        panel.setOrientation(LinearLayout.VERTICAL);
        int pad = Math.round(16 * getResources().getDisplayMetrics().density);
        panel.setPadding(pad, pad, pad, pad);
        Button open = new Button(this);
        open.setText("Open .zx");
        open.setOnClickListener(view -> {
            Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                              .addCategory(Intent.CATEGORY_OPENABLE)
                              .setType("*/*");
            startActivityForResult(pick, registerResult((code, data) -> {
                if (code == RESULT_OK && data != null && data.getData() != null) {
                    replaceImage(data);
                }
            }));
        });
        panel.addView(open);
        output = new TextView(this);
        output.setTypeface(Typeface.MONOSPACE);
        output.setTextIsSelectable(true);
        ScrollView scroll = new ScrollView(this);
        scroll.addView(output);
        panel.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        setContentView(panel);
        Uri uri =
            state == null ? getIntent().getData() : state.getParcelable("zx.document");
        getIntent().setData(uri);
        if (uri != null) {
            output.setText("Loading…");
            new Thread(() -> {
                try {
                    ByteBuffer image = readImage(uri);
                    runOnUiThread(() -> start(image));
                } catch (IOException | RuntimeException error) {
                    runOnUiThread(() -> output.setText(error.getMessage()));
                }
            }, "ZX document").start();
        }
    }

    private ByteBuffer readImage(Uri uri) throws IOException {
        ParcelFileDescriptor descriptor =
            getContentResolver().openFileDescriptor(uri, "r");
        if (descriptor == null) {
            throw new IOException("Cannot open document");
        }
        try (FileInputStream stream =
                 new ParcelFileDescriptor.AutoCloseInputStream(descriptor)) {
            long size = descriptor.getStatSize();
            if (size >= 0) {
                return stream.getChannel().map(FileChannel.MapMode.READ_ONLY, 0, size);
            }
            // A cloud document can be a non-seekable pipe. Spool it without
            // keeping another image-sized array on the Java heap.
            File file = File.createTempFile("image", ".zx", getCacheDir());
            try {
                try (FileOutputStream dest = new FileOutputStream(file)) {
                    byte[] buffer = new byte[32768];
                    int length;
                    while ((length = stream.read(buffer)) != -1) {
                        dest.write(buffer, 0, length);
                    }
                }
                try (FileInputStream input = new FileInputStream(file)) {
                    return input.getChannel().map(
                        FileChannel.MapMode.READ_ONLY, 0, file.length());
                }
            } finally {
                file.delete();
            }
        }
    }

    private void start(ByteBuffer image) {
        if (isFinishing() || isDestroyed()) {
            return;
        }
        output.setText("");
        try {
            CheckedRuntime.attach(this, image);
            active = true;
            String[] names = nativeExports();
            if (names == null) {
                showView();
                return;
            }
            if (names.length > 0) {
                Spinner menu = new Spinner(this);
                menu.setAdapter(new ArrayAdapter<>(
                    this, android.R.layout.simple_spinner_dropdown_item, names));
                panel.addView(menu, 1);
                EditText args = new EditText(this);
                args.setHint("JSON arguments");
                args.setText("[]");
                args.setSingleLine(true);
                panel.addView(args, 2);
                call = new Button(this);
                call.setText("Call");
                call.setOnClickListener(view
                    -> step(
                        (String) menu.getSelectedItem(), args.getText().toString()));
                panel.addView(call, 3);
                return;
            }
            step(null, "[]");
        } catch (IllegalArgumentException error) {
            detachRuntime();
            setContentView(panel);
            output.setText(error.getMessage());
        }
    }

    private void step(String name, String arguments) {
        if (!active) {
            return;
        }
        boolean pending = false;
        try {
            pending = nativeStep(name, arguments);
        } catch (IllegalArgumentException error) {
            output.append(error.getMessage() + "\n");
        }
        if (call != null) {
            call.setEnabled(!pending);
        }
        if (pending) {
            output.postOnAnimation(next);
        }
    }

    private void appendOutput(byte[] bytes) {
        if (output.length() > 131072) {
            output.setText(
                output.getText().subSequence(output.length() - 65536, output.length()));
        }
        output.append(new String(bytes, StandardCharsets.UTF_8));
    }

    @Override
    protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putParcelable("zx.document", getIntent().getData());
    }

    private void replaceImage(Intent document) {
        getIntent().setData(document.getData());
        recreate();
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        if (intent.getData() != null) {
            replaceImage(intent);
        }
    }

    @Override
    void closeProgram() {
        if (getIntent().getData() != null) {
            replaceImage(new Intent());
        } else {
            super.closeProgram();
        }
    }

    @Override
    void detachRuntime() {
        active = false;
        output.removeCallbacks(next);
        super.detachRuntime();
    }
}
