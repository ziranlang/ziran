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
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.os.Bundle;
import android.os.SystemClock;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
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
        File tone = new File(context.getCacheDir(), "alarm.wav");
        // 250 ms of silent 8 kHz mono PCM16 exercises callbacks without sounding an alarm.
        ByteBuffer wav = ByteBuffer.allocate(4044).order(ByteOrder.LITTLE_ENDIAN);
        wav.putInt(0x46464952).putInt(4036).putInt(0x45564157).putInt(0x20746d66);
        wav.putInt(16).putShort((short) 1).putShort((short) 1).putInt(8000).putInt(16000);
        wav.putShort((short) 2).putShort((short) 16).putInt(0x61746164).putInt(4000);
        try (FileOutputStream stream = new FileOutputStream(tone)) {
            stream.write(wav.array());
        }
        require(prefs.edit().clear().putString("tone", android.net.Uri.fromFile(tone).toString())
            .putString("clip", tone.getPath()).commit(), "seed alarm tone");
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
        while (!prefs.getBoolean("played", false) && !prefs.contains("playbackError") && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        require(prefs.getBoolean("played", false) && !prefs.contains("playbackError"), "alarm playback " + prefs.getAll());
        while (!prefs.getBoolean("clipPlayed", false) && !prefs.contains("playbackError") && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        require(prefs.getBoolean("clipPlayed", false) && !prefs.contains("playbackError"), "clip playback " + prefs.getAll());
        report.putString("playback", "PASS");
        while (!prefs.getBoolean("motion", false) && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        require(prefs.getBoolean("motion", false), "motion samples " + prefs.getAll());
        report.putString("motion", "PASS");
        AudioManager audio = context.getSystemService(AudioManager.class);
        AudioFocusRequest interruption = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN_TRANSIENT_MAY_DUCK).build();
        require(audio.requestAudioFocus(interruption) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED, "temporary audio focus");
        try {
            while (!prefs.contains("focus") && SystemClock.elapsedRealtime() < deadline)
                SystemClock.sleep(20);
            require(prefs.getInt("focus", 0) == AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK, "duck callback " + prefs.getAll());
        } finally {
            audio.abandonAudioFocusRequest(interruption);
        }
        while (prefs.getInt("focus", 0) != AudioManager.AUDIOFOCUS_GAIN && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(20);
        require(prefs.getInt("focus", 0) == AudioManager.AUDIOFOCUS_GAIN, "focus regain " + prefs.getAll());
        report.putString("focus", "PASS");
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
        PendingIntent confirmation = PendingIntent.getBroadcast(context, 0,
            new Intent("CONFIRM").setClassName(context, pkg + ".AlarmReceiver")
                .setData(android.net.Uri.parse("sleep://awake/0/1777000555000")),
            PendingIntent.FLAG_NO_CREATE | PendingIntent.FLAG_IMMUTABLE);
        require(confirmation != null && confirmation.equals(notice.actions[0].actionIntent), "wake URI identity");
        Notification bedtime = findNotice(manager, null, 8);
        require(bedtime != null && (bedtime.flags & Notification.FLAG_AUTO_CANCEL) != 0
            && confirmation.equals(bedtime.contentIntent)
            && (notice.flags & Notification.FLAG_AUTO_CANCEL) == 0, "bedtime notification");
        notice.actions[0].actionIntent.send();
        while ((!prefs.getBoolean("confirmed", false) || findNotice(manager, "awake", 0) != null
                || findNotice(manager, null, 8) != null)
            && SystemClock.elapsedRealtime() < deadline) SystemClock.sleep(50);
        require(prefs.getBoolean("confirmed", false) && findNotice(manager, "awake", 0) == null, "wake confirmation");
        require(findNotice(manager, null, 8) == null, "bedtime notification remained");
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
