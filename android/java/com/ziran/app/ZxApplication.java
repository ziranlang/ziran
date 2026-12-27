package com.ziran.app;

/** Starts the packaged application once in each Android process. */
public abstract class ZxApplication extends android.app.Application {
    @Override
    public final void onCreate() {
        super.onCreate();
        CheckedRuntime.startApplication(this, getClass().getName());
    }
}
