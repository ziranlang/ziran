package org.ziranlang.pendingalarms.test

import android.app.Application
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.graphics.drawable.Icon

// Manifest alias of the packaged ZX activity, used by AlarmClockInfo.
class MainActivity
class AlarmApp : Application()

private fun record(context: Context, name: String, intent: Intent) {
    val prefs = context.getSharedPreferences("alarm", Context.MODE_PRIVATE)
    val due = intent.getLongExtra("due", -1L)
    if (intent.getIntExtra("id", -1) != 0) check(prefs.edit().putBoolean("unexpected", true).commit())
    check(prefs.edit().putLong(name, due).putInt("count", prefs.getInt("count", 0) + 1).commit())
}

class HueReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        check(intent.action == null)
        record(context, "hue", intent)
    }
}

class Bedtime : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        check(context.getSharedPreferences("alarm", Context.MODE_PRIVATE).edit().putBoolean("bedtime", true).commit())
    }
}

class AlarmReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action == "ASK") {
            val manager = context.getSystemService(NotificationManager::class.java)!!
            manager.createNotificationChannel(NotificationChannel("awake", "Wake-up checks", NotificationManager.IMPORTANCE_LOW))
            val reply = PendingIntent.getBroadcast(context, 0, Intent(context, AlarmReceiver::class.java)
                .setAction("CONFIRM"), PendingIntent.FLAG_IMMUTABLE)
            val builder = Notification.Builder(context, "awake").setSmallIcon(android.R.drawable.ic_media_play)
                .setContentTitle("Wake-up check").setOngoing(true).setTimeoutAfter(60000L)
                .addAction(Notification.Action.Builder(Icon.createWithResource(context, android.R.drawable.ic_media_play), "I’m awake", reply).build())
            val notice: Notification = builder.build()
            builder.setContentTitle("Are you awake?")
            manager.notify("awake", 0, notice)
        } else if (intent.action == "CONFIRM") {
            context.getSystemService(NotificationManager::class.java)!!.cancel("awake", 0)
            check(context.getSharedPreferences("alarm", Context.MODE_PRIVATE).edit().putBoolean("confirmed", true).commit())
        } else if (intent.action == "SCHEDULE") {
            val due = intent.getLongExtra("due", 0L)
            check(due > 0L)
            val early = due - 3000L
            scheduleFire(context, 0, due)
            scheduleFire(context, 37, early)
            cancelFire(context, 37)
            scheduleCheck(context, 0, early, early - 60000L)
            cancelCheck(context, 0)
            scheduleBedtime(context, 1234, early)
            cancelBedtime(context)
            scheduleHue(context, 37, early, due)
            cancelHue(context, 37)
            scheduleHue(context, 0, due - 1500L, due)
            check(context.getSharedPreferences("alarm", Context.MODE_PRIVATE).edit().putBoolean("scheduled", true).commit())
        } else {
            record(context, intent.action ?: "missing", intent)
            if (intent.action == "xyz.waozi.sleep.FIRE") {
                val due = intent.getLongExtra("due", -1L)
                context.startForegroundService(Intent(context, Ringer::class.java).setAction("RING").putExtra("due", due))
            }
        }
    }
}

private val Context.settings get() = getSharedPreferences("alarm", Context.MODE_PRIVATE)

private fun Service.notice(): Notification.Builder {
    val channel = NotificationChannel("wake", "Alarms", NotificationManager.IMPORTANCE_LOW)
    channel.setSound(null, null)
    getSystemService(NotificationManager::class.java)!!.createNotificationChannel(channel)
    return Notification.Builder(this, "wake").setSmallIcon(android.R.drawable.ic_media_play)
        .setOngoing(true).setVisibility(Notification.VISIBILITY_PUBLIC).setOnlyAlertOnce(true)
}

private fun Service.action(title: String): Notification.Action = Notification.Action.Builder(
    null as android.graphics.drawable.Icon?, title,
    PendingIntent.getService(this, 0, Intent(this, javaClass).setAction(title), PendingIntent.FLAG_IMMUTABLE)
).build()

class Ringer : Service() {
    private var first = 0

    override fun onBind(intent: Intent?) = null

    override fun onCreate() {
        super.onCreate()
        check(applicationContext is AlarmApp)
        check(settings.edit().putInt("created", settings.getInt("created", 0) + 1).commit())
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == "RING") {
            first = startId
            val home = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
            startForeground(2, notice().setCategory(Notification.CATEGORY_ALARM)
                .setContentTitle("Wake up").setContentText("Time to wake up")
                .setContentIntent(home).apply { addAction(action("DISMISS")) }.build())
            check(settings.edit().putLong("ring", intent.getLongExtra("due", -1L)).commit())
        } else {
            check(intent?.action == "DISMISS" && first > 0 && startId > first)
            check(!stopSelfResult(first))
            check(stopSelfResult(startId))
        }
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        check(settings.edit().putBoolean("destroyed", true).commit())
        super.onDestroy()
    }
}

fun main() {
    error("The alarm test runs without opening a window")
}
