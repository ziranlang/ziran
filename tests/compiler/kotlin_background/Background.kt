package probe

import android.app.PendingIntent
import android.app.job.*
import android.appwidget.*
import android.content.*
import android.widget.RemoteViews
import com.google.android.gms.location.*
import com.google.android.gms.tasks.Tasks
import java.util.concurrent.TimeUnit
import kotlinx.coroutines.*
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock

private val Context.jobs get() = getSystemService(JobScheduler::class.java)!!
private val Context.ready get() = packageName == "probe"

class Backup : JobService() {
    override fun onStartJob(params: JobParameters): Boolean {
        if (!ready) return false
        jobFinished(params, false)
        return true
    }
    override fun onStopJob(params: JobParameters): Boolean = ready
}

class Widget : AppWidgetProvider() {
    override fun onUpdate(context: Context, manager: AppWidgetManager, ids: IntArray) {
        val pending = goAsync()
        try {
            check(ids[0] == 12)
            val views = RemoteViews(context.packageName, 80)
            views.setTextViewText(81, "Wake up")
            val click = Intent(context, Widget::class.java).setAction(Intent.ACTION_MAIN)
            views.setOnClickPendingIntent(81, PendingIntent.getActivity(context, 81, click, PendingIntent.FLAG_IMMUTABLE))
            manager.updateAppWidget(manager.getAppWidgetIds(ComponentName(context, Widget::class.java)), views)
        } finally { pending.finish() }
    }
}

private fun Context.subscribe(enable: Boolean) {
    val token = PendingIntent.getBroadcast(this, 0, Intent(this, Events::class.java), PendingIntent.FLAG_MUTABLE)
    try {
        val client = ActivityRecognition.getClient(this)
        val task = if (enable) client.requestSleepSegmentUpdates(token, SleepSegmentRequest(SleepSegmentRequest.SEGMENT_EVENTS_ONLY))
            else client.removeSleepSegmentUpdates(token)
        Tasks.await(task, 7, TimeUnit.SECONDS)
        getSharedPreferences("probe", 0).edit().apply {
            if (enable) putLong("since", 100L)
            remove("error")
        }.apply()
    } catch (_: Exception) {
        token.cancel()
        println("failed")
    }
}

class Events : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        check(intent.getIntegerArrayListExtra("days").orEmpty().filter { it in 1..7 }.fold(0) { acc, d -> acc or (1 shl d) } == 8)
        if (SleepSegmentEvent.hasEvents(intent)) {
            for (event in SleepSegmentEvent.extractEvents(intent)) {
                if (event.status == SleepSegmentEvent.STATUS_SUCCESSFUL) println(event.endTimeMillis - event.startTimeMillis)
            }
        }
    }
}

fun main() {
    val ctx: Context = Backup()
    val job = JobInfo.Builder(42, ComponentName(ctx, Backup::class.java))
        .setPeriodic(TimeUnit.DAYS.toMillis(1)).setPersisted(true).build()
    check(ctx.jobs.schedule(job) == JobScheduler.RESULT_SUCCESS)
    ctx.jobs.cancel(42)
    CoroutineScope(Dispatchers.IO).launch {
        ctx.subscribe(true)
        Mutex().withLock {
            when (ctx.packageName) {
                "probe" -> ctx.subscribe(false)
            }
        }
    }
}
