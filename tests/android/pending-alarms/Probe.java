package org.ziranlang.pendingalarms.test;

import android.app.Activity;
import android.app.AlarmManager;
import android.app.Instrumentation;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;
import java.util.HashSet;
import java.util.Set;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

public final class Probe extends Instrumentation {
    private static final int FLAGS =
        PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE;
    private static final String FIRE = "xyz.waozi.sleep.FIRE";
    private static final String CHECK = "xyz.waozi.sleep.CHECK";
    private static final String REMIND = "xyz.waozi.sleep.BEDTIME";
    private static final LinkedBlockingQueue<Delivery> events =
        new LinkedBlockingQueue<>();
    private final Set<PendingIntent> tokens = new HashSet<>();

    private static final class Delivery {
        final long received = System.currentTimeMillis();
        final Class<?> receiver;
        final Intent intent;

        Delivery(Class<?> receiver, Intent intent) {
            this.receiver = receiver;
            this.intent = intent;
        }
    }

    public static class AlarmReceiver extends BroadcastReceiver {
        @Override
        public void onReceive(Context context, Intent intent) {
            events.add(new Delivery(getClass(), intent));
        }
    }
    public static final class HueReceiver extends AlarmReceiver {}
    public static final class Bedtime extends AlarmReceiver {}

    private static void require(boolean condition, String reason) {
        if (!condition) {
            throw new AssertionError(reason);
        }
    }

    // Use wake id zero to collide with Bedtime's fixed request code.
    private PendingIntent lookup(Class<?> receiver, String action, long value) {
        Intent intent = new Intent(getTargetContext(), receiver).setAction(action);
        if (receiver == Bedtime.class) {
            intent.putExtra("minute", (int) value);
        } else {
            intent.putExtra("id", 0).putExtra(
                CHECK.equals(action) ? "at" : "due", value);
        }
        PendingIntent token =
            PendingIntent.getBroadcast(getTargetContext(), 0, intent, FLAGS);
        tokens.add(token);
        return token;
    }

    private void exercise(AlarmManager alarms, Bundle report)
        throws InterruptedException {
        PendingIntent fire = lookup(AlarmReceiver.class, FIRE, 0);
        PendingIntent check = lookup(AlarmReceiver.class, CHECK, 0);
        PendingIntent hue = lookup(HueReceiver.class, null, 0);
        PendingIntent bedtime = lookup(Bedtime.class, REMIND, 1320);
        lookup(AlarmReceiver.class, null,
            0); // Same action as Hue, different component only.
        require(tokens.size() == 5, "action or receiver collision");
        report.putInt("distinctTokens", tokens.size());

        long due = System.currentTimeMillis() + 10000;
        alarms.setExact(AlarmManager.RTC_WAKEUP, due - 3000, check);
        alarms.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, due - 3000, bedtime);
        alarms.cancel(lookup(AlarmReceiver.class, CHECK, due));
        alarms.cancel(lookup(Bedtime.class, REMIND, -1));
        require(tokens.size() == 5, "cancel lookup created another token");

        // Keep the device's next alarm clock untouched. Both operations are one-shot,
        // but their PendingIntents must remain reusable after delivery.
        alarms.setExact(AlarmManager.RTC_WAKEUP, due, fire);
        alarms.cancel(hue);
        alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, due - 1500, hue);
        require(fire.equals(lookup(AlarmReceiver.class, FIRE, due)), "FIRE update");
        require(hue.equals(lookup(HueReceiver.class, null, due)), "Hue update");

        Set<Class<?>> seen = new HashSet<>();
        for (int i = 0; i < 2; ++i) {
            Delivery event = events.poll(25, TimeUnit.SECONDS);
            require(event != null, "timeout after " + seen);
            Intent intent = event.intent;
            boolean isHue =
                event.receiver == HueReceiver.class && intent.getAction() == null;
            boolean isFire = event.receiver == AlarmReceiver.class
                && FIRE.equals(intent.getAction());
            require((isHue || isFire) && seen.add(event.receiver),
                "unexpected delivery " + intent);
            require(intent.getIntExtra("id", -1) == 0
                    && intent.getLongExtra("due", -1) == due,
                "stale extras " + intent.getExtras());
            long late = event.received - (isHue ? due - 1500 : due);
            require(late >= 0, "early delivery " + late);
            report.putLong(isHue ? "hueLateMs" : "fireLateMs", late);
        }
        require(events.poll(5000, TimeUnit.MILLISECONDS) == null,
            "late or duplicate callback");
        require(
            fire.equals(lookup(AlarmReceiver.class, FIRE, 0)), "repeat FIRE lookup");
        require(hue.equals(lookup(HueReceiver.class, null, 0)), "repeat Hue lookup");
        require(
            check.equals(lookup(AlarmReceiver.class, CHECK, 0)), "repeat CHECK lookup");
        require(bedtime.equals(lookup(Bedtime.class, REMIND, 1320)),
            "repeat Bedtime lookup");
        report.putInt("callbacks", seen.size());
    }

    @Override
    public void onCreate(Bundle args) {
        super.onCreate(args);
        start();
    }

    @Override
    public void onStart() {
        Bundle report = new Bundle();
        AlarmManager alarms = getTargetContext().getSystemService(AlarmManager.class);
        int result = Activity.RESULT_CANCELED;
        try {
            exercise(alarms, report);
            report.putString("pendingAlarms", "PASS");
            result = Activity.RESULT_OK;
        } catch (Throwable failure) {
            report.putString("failure", Log.getStackTraceString(failure));
        } finally {
            for (PendingIntent token : tokens) {
                alarms.cancel(token);
                token.cancel();
            }
        }
        finish(result, report);
    }
}
