package org.ziranlang.pendingalarms.test

import android.app.AlarmManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.os.Bundle

// Bind Sleep's component names to the instrumentation manifest only for this APK.
typealias MainActivity = Probe.Home
typealias AlarmReceiver = Probe.AlarmReceiver
typealias HueReceiver = Probe.HueReceiver
typealias Bedtime = Probe.Bedtime

class AlarmScenario : Probe.KotlinScenario {
    // Retrieve without changing extras. The Java probe seeds id zero with stale values.
    private fun existing(context: Context, id: Int, intent: Intent): PendingIntent =
        checkNotNull(PendingIntent.getBroadcast(context, id, intent,
            PendingIntent.FLAG_NO_CREATE or PendingIntent.FLAG_IMMUTABLE))

    override fun schedule(context: Context, due: Long, home: PendingIntent, report: Bundle) {
        val alarms = context.getSystemService(AlarmManager::class.java)!!
        scheduleFire(context, 0, due)
        Probe.verifyClock(alarms, due, home)
        report.putString("alarmClockShow", "PASS")

        val early = due - 3000L
        scheduleFire(context, 37, early)
        Probe.verifyClock(alarms, early, home)
        cancelFire(context, 37)
        Probe.verifyClock(alarms, due, home)

        // Inspect the two broadcasts directly before cancelling their timers.
        val at = early - 60000L
        scheduleCheck(context, 0, early, at)
        Probe.verifyClock(alarms, early, home)
        val checkAction = "xyz.waozi.sleep.CHECK"
        existing(context, 0, Intent(context, AlarmReceiver::class.java).setAction(checkAction)).send()
        val checkEvent = Probe.awaitDelivery()
        check(checkEvent.receiver == AlarmReceiver::class.java && checkEvent.intent.action == checkAction)
        check(checkEvent.intent.getIntExtra("id", -1) == 0 && checkEvent.intent.getLongExtra("at", -1L) == at)
        cancelCheck(context, 0)
        Probe.verifyClock(alarms, due, home)
        report.putString("alarmClockCancel", "PASS")

        scheduleBedtime(context, 1234, early)
        val remind = "xyz.waozi.sleep.BEDTIME"
        existing(context, 0, Intent(context, Bedtime::class.java).setAction(remind)).send()
        val bedtime = Probe.awaitDelivery()
        check(bedtime.receiver == Bedtime::class.java && bedtime.intent.action == remind)
        check(bedtime.intent.getIntExtra("minute", -1) == 1234)
        cancelBedtime(context)
        report.putInt("directChecks", 2)

        scheduleHue(context, 37, early, due)
        existing(context, 37, Intent(context, HueReceiver::class.java))
        cancelHue(context, 37)
        scheduleHue(context, 0, due - 1500L, due)
    }
}
