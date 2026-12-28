package com.ziran.healthprobe;

import android.app.Instrumentation;
import android.os.Bundle;
import com.ziran.modules.HealthConnect;
import java.util.concurrent.atomic.AtomicReference;

/** Exercise the missing-provider path without requesting or accessing health data. */
public final class HealthProbe extends Instrumentation {
    @Override
    public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        start();
    }

    @Override
    public void onStart() {
        Bundle output = new Bundle();
        HealthConnect service =
            new HealthConnect(getTargetContext(), new AtomicReference<>());
        try {
            output.putString("status", service.call("{\"op\":\"status\"}"));
            output.putString("open", service.call("{\"op\":\"open\"}"));
            output.putString("settings", service.call("{\"op\":\"settings\"}"));
        } finally {
            service.close();
        }
        finish(-1, output);
    }
}
