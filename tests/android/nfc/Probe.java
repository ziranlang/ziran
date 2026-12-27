package org.ziranlang.nfc.test;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.nfc.NfcAdapter;
import android.os.Bundle;
import android.util.Log;
import com.ziran.app.ZxNfc;

public final class Probe extends Instrumentation {
    @Override
    public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        start();
    }

    @Override
    public void onStart() {
        Bundle result = new Bundle();
        Activity activity =
            startActivitySync(new Intent(getTargetContext(), Activity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        runOnMainSync(() -> {
            try (ZxNfc host = new ZxNfc(activity)) {
                NfcAdapter adapter = NfcAdapter.getDefaultAdapter(activity);
                boolean enabled = adapter != null && adapter.isEnabled();
                result.putBoolean("available", host.available());
                result.putBoolean("enabled", host.enabled());
                host.onResume();
                if (host.available() != (adapter != null) || host.enabled() != enabled
                    || host.start(id -> {}) != enabled) {
                    throw new AssertionError("Reader state differs from Android");
                }
                host.onPause();
                host.onResume();
                host.stop();
            } catch (Throwable failure) {
                result.putString("failure", Log.getStackTraceString(failure));
            } finally {
                activity.finish();
            }
        });
        finish(result.containsKey("failure") ? Activity.RESULT_CANCELED
                                             : Activity.RESULT_OK,
            result);
    }
}
