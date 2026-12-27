package org.ziranlang.barcode.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.res.AssetManager;
import android.os.Bundle;

public final class Probe extends Instrumentation {
    private static native int runImage(Context app, AssetManager assets);

    @Override
    public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        start();
    }

    @Override
    public void onStart() {
        System.loadLibrary("probe");
        Context app = getTargetContext();
        int status = runImage(app, app.getAssets());
        Bundle result = new Bundle();
        result.putInt("scan", status);
        finish(status == 100 ? Activity.RESULT_OK : Activity.RESULT_CANCELED, result);
    }
}
