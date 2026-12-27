package org.ziranlang.receiverdriver;

import android.app.Activity;
import android.app.AlarmManager;
import android.app.Instrumentation;
import android.app.PendingIntent;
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

    private void exercise(Context context, AlarmManager alarms, Bundle report) {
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
        while ((prefs.getInt("count", 0) < 2 || !prefs.getBoolean("destroyed", false))
            && SystemClock.elapsedRealtime() < deadline)
            SystemClock.sleep(50);
        SystemClock.sleep(2000);
        require(prefs.getInt("count", 0) == 2 && !prefs.contains("bedtime")
            && prefs.getLong("xyz.waozi.sleep.FIRE", -1) == due && prefs.getLong("hue", -1) == due,
            "unexpected deliveries " + prefs.getAll());
        require(!prefs.contains("unexpected") && prefs.getInt("created", 0) == 1
            && prefs.getLong("ring", -1) == due && prefs.getBoolean("destroyed", false),
            "ringer lifecycle " + prefs.getAll());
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
