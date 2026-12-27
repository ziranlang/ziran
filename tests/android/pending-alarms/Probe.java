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
import java.util.Objects;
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

    public static final class Home extends Activity {
        @Override
        protected void onCreate(Bundle state) {
            super.onCreate(state);
            finish();
        }
    }

    static final class Delivery {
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

    static void verifyClock(AlarmManager alarms, long due, PendingIntent home) {
        AlarmManager.AlarmClockInfo next = alarms.getNextAlarmClock();
        require(next != null && next.getTriggerTime() == due, "wrong next alarm time");
        require(home.equals(next.getShowIntent()), "wrong show intent");
    }

    private static void verifyRestored(
        AlarmManager alarms, AlarmManager.AlarmClockInfo before) {
        AlarmManager.AlarmClockInfo after = alarms.getNextAlarmClock();
        require(before == null
                ? after == null
                : after != null && before.getTriggerTime() == after.getTriggerTime()
                    && Objects.equals(before.getShowIntent(), after.getShowIntent()),
            "next alarm changed");
    }

    private boolean kotlin;

    interface KotlinScenario {
        void schedule(Context context, long due, PendingIntent home, Bundle report)
            throws Exception;
    }

    static Delivery awaitDelivery() throws InterruptedException {
        Delivery event = events.poll(5, TimeUnit.SECONDS);
        require(event != null, "missing direct delivery");
        return event;
    }

    private void exercise(AlarmManager alarms, Bundle report) throws Exception {
        PendingIntent fire = lookup(AlarmReceiver.class, FIRE, 0);
        PendingIntent check = lookup(AlarmReceiver.class, CHECK, 0);
        PendingIntent hue = lookup(HueReceiver.class, null, 0);
        PendingIntent bedtime = lookup(Bedtime.class, REMIND, 1320);
        lookup(AlarmReceiver.class, null,
            0); // Same action as Hue, different component only.
        require(tokens.size() == 5, "action or receiver collision");
        report.putInt("distinctTokens", tokens.size());

        long due = System.currentTimeMillis() + 10000;
        Context context = getTargetContext();
        PendingIntent home = PendingIntent.getActivity(
            context, 0, new Intent(context, Home.class), FLAGS);
        require(tokens.add(home), "show intent collided with broadcast");
        if (kotlin) {
            KotlinScenario scenario =
                (KotlinScenario) Class
                    .forName("org.ziranlang.pendingalarms.test.AlarmScenario")
                    .getConstructor()
                    .newInstance();
            scenario.schedule(context, due, home, report);
            report.putString("kotlin", "PASS");
        } else {
            alarms.setAlarmClock(new AlarmManager.AlarmClockInfo(due, home), fire);
            verifyClock(alarms, due, home);
            report.putString("alarmClockShow", "PASS");

            // Sleep's earlier awake check shares the home intent and wake id with FIRE.
            long at = due - 3000;
            alarms.setAlarmClock(new AlarmManager.AlarmClockInfo(at, home),
                lookup(AlarmReceiver.class, CHECK, at));
            verifyClock(alarms, at, home);
            alarms.setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, at, bedtime);
            alarms.cancel(lookup(AlarmReceiver.class, CHECK, 0));
            alarms.cancel(lookup(Bedtime.class, REMIND, -1));
            require(tokens.size() == 6, "cancel lookup created another token");
            verifyClock(alarms, due, home);
            report.putString("alarmClockCancel", "PASS");

            alarms.cancel(hue);
            alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, due - 1500, hue);
            require(fire.equals(lookup(AlarmReceiver.class, FIRE, due)), "FIRE update");
            require(hue.equals(lookup(HueReceiver.class, null, due)), "Hue update");
        }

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
            require(late >= 0 && late <= 2000, "dispatch outside 0-2000 ms: " + late);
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
        kotlin = args != null && "true".equals(args.getString("kotlin"));
        start();
    }

    @Override
    public void onStart() {
        Bundle report = new Bundle();
        AlarmManager alarms = getTargetContext().getSystemService(AlarmManager.class);
        int result = Activity.RESULT_CANCELED;
        try {
            AlarmManager.AlarmClockInfo before = alarms.getNextAlarmClock();
            require(before == null
                    || before.getTriggerTime() > System.currentTimeMillis() + 90000,
                "refusing to overlap an imminent user alarm");
            try {
                exercise(alarms, report);
                verifyRestored(alarms, before);
            } finally {
                for (PendingIntent token : tokens) {
                    alarms.cancel(token);
                    token.cancel();
                }
                verifyRestored(alarms, before);
            }
            report.putString("alarmClockRestored", "PASS");
            report.putString("pendingAlarms", "PASS");
            result = Activity.RESULT_OK;
        } catch (Throwable failure) {
            report.putString("failure", Log.getStackTraceString(failure));
        }
        finish(result, report);
    }
}
