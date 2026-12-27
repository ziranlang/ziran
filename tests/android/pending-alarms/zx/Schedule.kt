package org.ziranlang.pendingalarms.test

import android.app.Application
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent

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
        if (intent.action == "SCHEDULE") {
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
                context.startService(Intent(context, Ringer::class.java).setAction("RING").putExtra("due", due))
                context.startService(Intent(context, Ringer::class.java).setAction("DISMISS"))
            }
        }
    }
}

private val Context.settings get() = getSharedPreferences("alarm", Context.MODE_PRIVATE)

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
