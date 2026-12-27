package org.ziranlang.discovery.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.res.AssetManager;
import android.os.Bundle;
import com.ziran.modules.BleDiscovery;

public final class Probe extends Instrumentation {
    private static native int settings(Context app, AssetManager assets);
    @Override
    public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        start();
    }
    private void check(String result, String expected) {
        if (!expected.equals(result))
            throw new AssertionError(result);
    }
    @Override
    public void onStart() {
        System.loadLibrary("probe");
        Context app = getTargetContext();
        if (settings(app, app.getAssets()) != 2)
            throw new AssertionError("Kotlin scan settings");
        BleDiscovery provider = new BleDiscovery(getTargetContext());
        Bundle out = new Bundle();
        String request = "start:0000180d-0000-1000-8000-00805f9b34fb";
        try {
            check(provider.call("start:"), "{\"error\":\"IllegalArgumentException\"}");
            check(provider.call("start:1-1-1-1-1"),
                "{\"error\":\"IllegalArgumentException\"}");
            check(provider.call(request), "{}");
            check(provider.call("poll"), "{\"failure\":-1}");
            check(provider.call("poll"), "{}");
            check(provider.call(request), "{}");
            check(provider.call("stop"), "{}");
            check(provider.call("poll"), "{}");
        } finally {
            provider.close();
        }
        waitForIdleSync();
        check(provider.call(request), "{\"error\":\"IllegalStateException\"}");
        out.putString("discovery", "PASS");
        finish(Activity.RESULT_OK, out);
    }
}
