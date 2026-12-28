package com.ziran.app;

import android.app.PendingIntent;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicLong;

/** One image's pending intent handles. Other host services resolve them by name. */
public final class ZxPendingIntents {
    private static final AtomicLong last = new AtomicLong();
    private static final Map<String, PendingIntent> live = new ConcurrentHashMap<>();
    private final HashMap<String, PendingIntent> owned = new HashMap<>();

    private static PendingIntent known(PendingIntent intent) {
        if (intent == null)
            throw new IllegalArgumentException("Unknown pending intent");
        return intent;
    }

    public static PendingIntent find(String handle) {
        return known(live.get(handle));
    }

    public PendingIntent get(String handle) {
        return known(owned.get(handle));
    }

    /** Android decides identity. An equal token keeps its handle. */
    public String add(PendingIntent intent) {
        for (Map.Entry<String, PendingIntent> entry : owned.entrySet()) {
            if (entry.getValue().equals(intent))
                return entry.getKey();
        }
        String handle = Long.toString(last.incrementAndGet());
        owned.put(handle, intent);
        live.put(handle, intent);
        return handle;
    }

    public void clear() {
        live.keySet().removeAll(owned.keySet());
        owned.clear();
    }
}
