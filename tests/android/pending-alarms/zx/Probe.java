package org.ziranlang.receiverdriver;

import android.app.Activity;
import android.app.AlarmManager;
import android.app.Instrumentation;
import android.app.Notification;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.service.notification.StatusBarNotification;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Bundle;
import android.os.SystemClock;
import java.util.Objects;

public final class Probe extends Instrumentation {
    @Override
    public void onCreate(Bundle arguments) {
        start();
    }

    private static void require(boolean ok, String description) {
        if (!ok) throw new AssertionError(description);
    }

    private static Notification findNotice(NotificationManager manager, String tag, int id) {
        for (StatusBarNotification active : manager.getActiveNotifications()) {
            if (active.getId() == id && Objects.equals(active.getTag(), tag)) return active.getNotification();
        }
        return null;
    }

    private void exercise(Context context, AlarmManager alarms, Bundle report) throws Exception {
        SharedPreferences prefs = context.getSharedPreferences("alarm", Context.MODE_PRIVATE);
        require(prefs.edit().clear().commit(), "clear test preferences");
        String pkg = context.getPackageName();
        long due = System.currentTimeMillis() + 10000;
        context.sendBroadcast(new Intent("SCHEDULE").setClassName(context, pkg + ".AlarmReceiver")
            .putExtra("due", due));
        long deadline = SystemClock.elapsedRealtime() + 5000;
        while (!prefs.getBoolean("scheduled", false) && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        require(prefs.getBoolean("scheduled", false), "ZX did not finish scheduling");
        PendingIntent show = PendingIntent.getActivity(context, 0,
            new Intent().setClassName(context, pkg + ".MainActivity"),
            PendingIntent.FLAG_NO_CREATE | PendingIntent.FLAG_IMMUTABLE);
        AlarmManager.AlarmClockInfo next = alarms.getNextAlarmClock();
        require(show != null && next != null && next.getTriggerTime() == due
            && show.equals(next.getShowIntent()), "expected FIRE clock and home intent");
        report.putString("clock", "PASS");
        deadline = SystemClock.elapsedRealtime() + 17000;
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        Notification notice;
        while ((notice = findNotice(manager, null, 2)) == null && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        require(notice != null && (notice.flags & Notification.FLAG_FOREGROUND_SERVICE) != 0
            && (notice.flags & Notification.FLAG_ONGOING_EVENT) != 0
            && (notice.flags & Notification.FLAG_ONLY_ALERT_ONCE) != 0
            && notice.visibility == Notification.VISIBILITY_PUBLIC && "wake".equals(notice.getChannelId())
            && Notification.CATEGORY_ALARM.equals(notice.category) && show.equals(notice.contentIntent)
            && "Wake up".contentEquals(notice.extras.getCharSequence(Notification.EXTRA_TITLE))
            && "Time to wake up".contentEquals(notice.extras.getCharSequence(Notification.EXTRA_TEXT))
            && notice.getSmallIcon().getResId() == android.R.drawable.ic_media_play
            && manager.getNotificationChannel("wake").getSound() == null, "foreground alarm notification");
        require(notice.actions.length == 1 && "DISMISS".contentEquals(notice.actions[0].title), "dismiss action");
        notice.actions[0].actionIntent.send();
        while ((prefs.getInt("count", 0) < 2 || !prefs.getBoolean("destroyed", false) || findNotice(manager, null, 2) != null)
            && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        SystemClock.sleep(2000);
        require(prefs.getInt("count", 0) == 2 && !prefs.contains("bedtime")
            && prefs.getLong("xyz.waozi.sleep.FIRE", -1) == due && prefs.getLong("hue", -1) == due,
            "unexpected deliveries " + prefs.getAll());
        require(!prefs.contains("unexpected") && prefs.getInt("created", 0) == 1
            && prefs.getLong("ring", -1) == due && prefs.getBoolean("destroyed", false),
            "ringer lifecycle " + prefs.getAll());
        require(findNotice(manager, null, 2) == null, "notification remained after dismissal");
        context.sendBroadcast(new Intent("ASK").setClassName(context, pkg + ".AlarmReceiver"));
        deadline = SystemClock.elapsedRealtime() + 5000;
        while ((notice = findNotice(manager, "awake", 0)) == null && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        require(notice != null && "awake".equals(notice.getChannelId()) && notice.getTimeoutAfter() == 60000L
            && "Are you awake?".contentEquals(notice.extras.getCharSequence(Notification.EXTRA_TITLE))
            && notice.actions.length == 1 && notice.actions[0].getIcon().getResId() == android.R.drawable.ic_media_play
            && "I’m awake".contentEquals(notice.actions[0].title), "wake check " + (notice == null ? "missing" : notice.extras.getCharSequence(Notification.EXTRA_TITLE)));
        notice.actions[0].actionIntent.send();
        while ((!prefs.getBoolean("confirmed", false) || findNotice(manager, "awake", 0) != null)
            && SystemClock.elapsedRealtime() < deadline) SystemClock.sleep(50);
        require(prefs.getBoolean("confirmed", false) && findNotice(manager, "awake", 0) == null, "wake confirmation");
        report.putString("awake", "PASS");
        report.putString("notification", "PASS");
        report.putString("ringer", "PASS");
        report.putInt("callbacks", 2);
    }

    @Override
    public void onStart() {
        Bundle report = new Bundle();
        int result = Activity.RESULT_CANCELED;
        try {
            Context app = getTargetContext();
            AlarmManager alarms = app.getSystemService(AlarmManager.class);
            AlarmManager.AlarmClockInfo before = alarms.getNextAlarmClock();
            require(before == null || before.getTriggerTime() > System.currentTimeMillis() + 90000,
                "another alarm is imminent");
            exercise(app, alarms, report);
            AlarmManager.AlarmClockInfo after = alarms.getNextAlarmClock();
            require(before == null ? after == null : after != null
                && before.getTriggerTime() == after.getTriggerTime()
                && Objects.equals(before.getShowIntent(), after.getShowIntent()), "previous clock changed");
            report.putString("alarms", "PASS");
            result = Activity.RESULT_OK;
        } catch (Throwable failure) {
            report.putString("failure", android.util.Log.getStackTraceString(failure));
        }
        finish(result, report);
    }
}
