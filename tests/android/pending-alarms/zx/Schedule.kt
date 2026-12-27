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
import android.hardware.Sensor
import android.hardware.SensorEvent
import android.hardware.SensorEventListener
import android.hardware.SensorManager
import android.media.AudioAttributes
import android.media.AudioFocusRequest
import android.media.AudioManager
import android.media.MediaPlayer
import android.os.PowerManager
import android.os.VibrationEffect
import android.os.Vibrator
import android.widget.Toast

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
        checkHueResponses()
        record(context, "hue", intent)
    }
}

class Bedtime : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        check(context.getSharedPreferences("alarm", Context.MODE_PRIVATE).edit().putBoolean("bedtime", true).commit())
    }
}

data class Wake(val id: Int, val due: Long, val label: String, val challenge: Boolean) : java.io.Serializable {
    fun title() = if (challenge) label else "No challenge"
}

@Suppress("DEPRECATION")
class AlarmReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action == "ASK") {
            val manager = context.getSystemService(NotificationManager::class.java)!!
            manager.createNotificationChannel(NotificationChannel("awake", "Wake-up checks", NotificationManager.IMPORTANCE_LOW))
            val reply = PendingIntent.getBroadcast(context, 0, Intent(context, AlarmReceiver::class.java)
                .setAction("CONFIRM").setData(android.net.Uri.parse("sleep://awake/0/1777000555000"))
                .putExtra("at", 1777000555000L), PendingIntent.FLAG_IMMUTABLE)
            val builder = Notification.Builder(context, "awake").setSmallIcon(android.R.drawable.ic_media_play)
                .setContentTitle("Wake-up check").setOngoing(true).setTimeoutAfter(60000L)
                .addAction(Notification.Action.Builder(Icon.createWithResource(context, android.R.drawable.ic_media_play), "I’m awake", reply).build())
            val notice: Notification = builder.build()
            builder.setContentTitle("Are you awake?")
            manager.notify(8, Notification.Builder(context, "awake")
                .setSmallIcon(android.R.drawable.ic_media_play)
                .setContentTitle("Bedtime").setContentIntent(reply).setAutoCancel(true).build())
            manager.notify("awake", 0, notice)
        } else if (intent.action == "CONFIRM") {
            Toast.makeText(context, "Wake-up confirmed", Toast.LENGTH_SHORT).show()
            check(intent.getStringExtra("absent").orEmpty() == "")
            check(intent.dataString == "sleep://awake/0/1777000555000")
            check(intent.data?.lastPathSegment == "1777000555000")
            check(intent.getLongExtra("at", -1L) == 1777000555000L)
            val manager = context.getSystemService(NotificationManager::class.java)!!
            manager.cancel(8)
            manager.cancel("awake", 0)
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
                val wake = Wake(0, due, "Wake up", true)
                val ring = Intent(context, Ringer::class.java).setAction("RING")
                    .putExtra("due", due).putExtra("wake", wake)
                check(ring.getSerializableExtra("wake") === wake)
                context.startForegroundService(ring)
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

@Suppress("DEPRECATION")
class Ringer : Service(), SensorEventListener {
    private var lastSample = 0L
    override fun onAccuracyChanged(sensor: Sensor?, accuracy: Int) = Unit
    override fun onSensorChanged(event: SensorEvent) {
        val values = event.values.clone()
        check(values.size == 3 && values !== event.values && values[0] == event.values[0])
        if (lastSample > 0L && event.timestamp > lastSample) {
            getSystemService(SensorManager::class.java)!!.unregisterListener(this)
            check(settings.edit().putBoolean("motion", true).commit())
        }
        lastSample = event.timestamp
    }

    private var first = 0
    private val focus = AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
        .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
        .setWillPauseWhenDucked(true)
        .setOnAudioFocusChangeListener { change ->
            check(settings.edit().putInt("focus", change).commit())
        }.build()
    private var player: MediaPlayer? = null
    private var lock: PowerManager.WakeLock? = null

    private fun playClip(path: String, offsetMs: Long) {
        val clip = MediaPlayer()
        player = clip
        clip.setOnPreparedListener {
            it.setVolume(0f, 0f)
            it.seekTo(offsetMs, MediaPlayer.SEEK_CLOSEST)
            it.start()
        }
        clip.setOnErrorListener { _, what, _ ->
            settings.edit().putInt("playbackError", what).commit()
            true
        }
        clip.setOnCompletionListener {
            check(it === player)
            check(settings.edit().putBoolean("clipPlayed", true).commit())
        }
        clip.setDataSource(path)
        clip.prepareAsync()
    }

    override fun onBind(intent: Intent?) = null

    override fun onCreate() {
        super.onCreate()
        check(applicationContext is AlarmApp)
        check(settings.edit().putInt("created", settings.getInt("created", 0) + 1).commit())
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == "RING") {
            val wake = intent.getSerializableExtra("wake") as Wake
            check(intent.getSerializableExtra("wake") === wake)
            check(wake == Wake(0, intent.getLongExtra("due", -1L), "Wake up", true))
            check(intent.getStringExtra("wake") == null && intent.getSerializableExtra("absent") == null)
            lock = getSystemService(PowerManager::class.java)!!
                .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "zx:alarm-test")
                .apply {
                    setReferenceCounted(false)
                    acquire(15000L)
                }
            lock?.acquire(15000L)
            check(lock?.isHeld == true)
            val vibrator = getSystemService(Vibrator::class.java)!!
            vibrator.vibrate(VibrationEffect.createWaveform(longArrayOf(5000, 1), -1))
            vibrator.cancel()
            check(android.provider.Settings.System.DEFAULT_ALARM_ALERT_URI.toString() == "content://settings/system/alarm_alert")
            check(getSystemService(AudioManager::class.java)!!.requestAudioFocus(focus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED)
            check(settings.getString("missing", null).orEmpty() == "")
            check(settings.getStringSet("lights", null).orEmpty().isEmpty())
            val sensors = getSystemService(SensorManager::class.java)!!
            check(sensors.registerListener(this, sensors.getDefaultSensor(Sensor.TYPE_ACCELEROMETER), 200000))
            player = MediaPlayer().apply {
                setWakeMode(applicationContext, PowerManager.PARTIAL_WAKE_LOCK)
                setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_ALARM).build())
                isLooping = true
                setOnPreparedListener { media ->
                    check(media.isLooping)
                    media.isLooping = false
                    media.setVolume(0f, 0f)
                    media.start()
                }
                setOnErrorListener { _, what, _ ->
                    settings.edit().putInt("playbackError", what).commit()
                    true
                }
                setOnCompletionListener { media ->
                    check(media === player && !media.isLooping)
                    check(settings.edit().putBoolean("played", true).commit())
                    media.release()
                    playClip(settings.getString("clip", "")!!, 100L)
                }
                setDataSource(applicationContext, android.net.Uri.parse(settings.getString("tone", "")!!))
                prepareAsync()
            }
            first = startId
            val home = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE)
            startForeground(2, notice().setCategory(Notification.CATEGORY_ALARM)
                .setContentTitle(wake.title()).setContentText("Time to wake up")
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
        check(lock?.isHeld == true)
        getSystemService(SensorManager::class.java)!!.unregisterListener(this)
        player?.release()
        check(getSystemService(AudioManager::class.java)!!.abandonAudioFocusRequest(focus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED)
        lock?.release()
        check(lock?.isHeld == false)
        check(settings.edit().putBoolean("destroyed", true).commit())
        super.onDestroy()
    }
}

fun main() {
    error("The alarm test runs without opening a window")
}
