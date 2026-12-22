package com.ziran.app;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.os.PowerManager;
import android.util.Log;

/** Keeps a user-started playback session running while its activity is hidden. */
public final class SessionPlaybackService extends Service {
    private static final String CHANNEL = "active_session";
    private static final int NOTIFICATION = 3001;
    private static SessionPlaybackService active;
    private static boolean requested, starting;
    private static String status = "";

    private PowerManager.WakeLock wakeLock;

    static boolean configure(Context context, boolean enabled, String text) {
        boolean changed = !status.equals(text);
        status = text;
        requested = enabled;
        if (!enabled) {
            if (active != null) {
                active = null;
                context.stopService(new Intent(context, SessionPlaybackService.class));
            }
            return true;
        }
        if (active != null) {
            if (changed) {
                NotificationManager manager =
                    (NotificationManager) context.getSystemService(
                        NOTIFICATION_SERVICE);
                manager.notify(NOTIFICATION, active.notification());
            }
            return true;
        }
        if (!starting) {
            Intent intent = new Intent(context, SessionPlaybackService.class);
            try {
                if (Build.VERSION.SDK_INT >= 26) {
                    starting = context.startForegroundService(intent) != null;
                } else {
                    starting = context.startService(intent) != null;
                }
            } catch (IllegalStateException | SecurityException refused) {
                requested = false;
                Log.w("Ziran", "Could not start playback in the background", refused);
                return false;
            }
        }
        return starting;
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        Notification notification = notification();
        if (Build.VERSION.SDK_INT >= 29) {
            startForeground(NOTIFICATION, notification,
                ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
        } else {
            startForeground(NOTIFICATION, notification);
        }
        active = this;
        starting = false;
        if (!requested) {
            stopSelf(startId);
        } else if (wakeLock == null) {
            PowerManager power = (PowerManager) getSystemService(POWER_SERVICE);
            wakeLock = power.newWakeLock(
                PowerManager.PARTIAL_WAKE_LOCK, getPackageName() + ":active_session");
            wakeLock.setReferenceCounted(false);
            wakeLock.acquire();
        }
        return START_NOT_STICKY;
    }

    private Notification notification() {
        CharSequence name = getApplicationInfo().loadLabel(getPackageManager());
        Notification.Builder builder;
        if (Build.VERSION.SDK_INT >= 26) {
            getSystemService(NotificationManager.class)
                .createNotificationChannel(new NotificationChannel(
                    CHANNEL, name, NotificationManager.IMPORTANCE_LOW));
            builder = new Notification.Builder(this, CHANNEL);
        } else {
            builder = new Notification.Builder(this);
        }
        Intent launch = new Intent(this, ZxActivity.class)
                            .setFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP
                                | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        PendingIntent content = PendingIntent.getActivity(this, 0, launch,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        return builder.setSmallIcon(android.R.drawable.ic_media_play)
            .setContentTitle(name)
            .setContentText(status)
            .setContentIntent(content)
            .setCategory(Notification.CATEGORY_TRANSPORT)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setShowWhen(false)
            .build();
    }

    @Override
    public void onDestroy() {
        if (active == this) {
            active = null;
        }
        if (wakeLock != null && wakeLock.isHeld()) {
            wakeLock.release();
        }
        if (Build.VERSION.SDK_INT >= 24) {
            stopForeground(STOP_FOREGROUND_REMOVE);
        } else {
            stopForeground(true);
        }
        super.onDestroy();
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }
}
