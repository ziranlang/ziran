package org.ziranlang.discovery.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.res.AssetManager;
import android.location.LocationManager;
import android.os.Bundle;
import com.ziran.modules.BleDiscovery;
import com.ziran.modules.LocationSettings;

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
        LocationManager manager = app.getSystemService(LocationManager.class);
        LocationSettings location = new LocationSettings(app);
        check(location.call("available"), "true");
        boolean enabled = manager.isLocationEnabled();
        check(location.call("enabled"), Boolean.toString(enabled));
        if (location.call("unknown") != null)
            throw new AssertionError("unknown location request");
        location.close();
        if (settings(app, app.getAssets()) != (enabled ? 3 : 2))
            throw new AssertionError("Kotlin scan and location settings");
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
