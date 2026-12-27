package com.ziran.app;

import android.content.BroadcastReceiver;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import org.json.JSONException;

/** Base class for the package's private manifest receivers. */
public abstract class ZxBroadcastReceiver extends BroadcastReceiver {
    @Override
    public final void onReceive(Context context, Intent intent) {
        ComponentName destination = new ComponentName(context, getClass());
        if (!destination.equals(intent.getComponent()))
            throw new IllegalArgumentException("Unexpected broadcast destination");
        String request;
        try {
            request = BroadcastMessage.encode(intent);
        } catch (JSONException error) {
            throw new IllegalArgumentException("Invalid broadcast message", error);
        }
        CheckedRuntime.broadcast(context, request, goAsync());
    }
}
