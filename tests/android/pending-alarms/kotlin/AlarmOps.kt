package org.ziranlang.pendingalarms.test

import android.app.AlarmManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent

private const val FLAGS = PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE

private fun manager(context: Context) = context.getSystemService(AlarmManager::class.java)!!

private fun clock(context: Context, due: Long): AlarmManager.AlarmClockInfo {
    val home = PendingIntent.getActivity(context, 0, Intent(context, MainActivity::class.java), FLAGS)
    return AlarmManager.AlarmClockInfo(due, home)
}

private fun fireIntent(context: Context, id: Int, due: Long): PendingIntent {
    val intent = Intent(context, AlarmReceiver::class.java).setAction("xyz.waozi.sleep.FIRE")
        .putExtra("id", id).putExtra("due", due)
    return PendingIntent.getBroadcast(context, id, intent, FLAGS)
}

fun scheduleFire(context: Context, id: Int, due: Long) {
    manager(context).setAlarmClock(clock(context, due), fireIntent(context, id, due))
}

fun cancelFire(context: Context, id: Int) {
    manager(context).cancel(fireIntent(context, id, 0L))
}

private fun checkIntent(context: Context, id: Int, at: Long): PendingIntent {
    val intent = Intent(context, AlarmReceiver::class.java).setAction("xyz.waozi.sleep.CHECK")
        .putExtra("id", id).putExtra("at", at)
    return PendingIntent.getBroadcast(context, id, intent, FLAGS)
}

// A second check fires at the deadline but carries the original check time.
fun scheduleCheck(context: Context, id: Int, due: Long, at: Long) {
    manager(context).setAlarmClock(clock(context, due), checkIntent(context, id, at))
}

fun cancelCheck(context: Context, id: Int) {
    manager(context).cancel(checkIntent(context, id, 0L))
}

private fun hueIntent(context: Context, id: Int, due: Long): PendingIntent {
    val intent = Intent(context, HueReceiver::class.java).putExtra("id", id).putExtra("due", due)
    return PendingIntent.getBroadcast(context, id, intent, FLAGS)
}

fun scheduleHue(context: Context, id: Int, triggerAt: Long, due: Long) {
    val alarms = manager(context)
    val event = hueIntent(context, id, due)
    alarms.cancel(event)
    alarms.setExactAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, triggerAt, event)
}

fun cancelHue(context: Context, id: Int) {
    manager(context).cancel(hueIntent(context, id, 0L))
}

private fun bedtimeIntent(context: Context, minute: Int): PendingIntent {
    val intent = Intent(context, Bedtime::class.java).setAction("xyz.waozi.sleep.BEDTIME")
        .putExtra("minute", minute)
    return PendingIntent.getBroadcast(context, 0, intent, FLAGS)
}

fun scheduleBedtime(context: Context, minute: Int, due: Long) {
    manager(context).setAndAllowWhileIdle(AlarmManager.RTC_WAKEUP, due, bedtimeIntent(context, minute))
}

fun cancelBedtime(context: Context) {
    manager(context).cancel(bedtimeIntent(context, -1))
}
