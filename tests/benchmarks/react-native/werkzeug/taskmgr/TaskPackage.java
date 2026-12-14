package com.helloworld;

import com.facebook.react.ReactPackage;
import com.facebook.react.bridge.NativeModule;
import com.facebook.react.bridge.ReactApplicationContext;
import com.facebook.react.bridge.ReactContextBaseJavaModule;
import com.facebook.react.bridge.ReactMethod;
import com.facebook.react.uimanager.ViewManager;
import com.ziran.modules.TaskManager;
import java.util.Collections;
import java.util.List;

public final class TaskPackage implements ReactPackage {
    public static final class Monitor extends ReactContextBaseJavaModule {
        private final TaskManager provider;

        Monitor(ReactApplicationContext context) {
            super(context);
            provider = new TaskManager(context);
        }

        @Override
        public String getName() {
            return "TaskManager";
        }

        @ReactMethod(isBlockingSynchronousMethod = true)
        public String request(String command) {
            return provider.call(command);
        }

        @Override
        public void invalidate() {
            provider.close();
            super.invalidate();
        }
    }

    @Override
    public List<NativeModule> createNativeModules(ReactApplicationContext context) {
        return Collections.singletonList(new Monitor(context));
    }

    @Override
    public List<ViewManager> createViewManagers(ReactApplicationContext context) {
        return Collections.emptyList();
    }
}
