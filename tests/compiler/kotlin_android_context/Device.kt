package xyz.waozi.sleep

import android.content.Context
import android.content.SharedPreferences
import android.content.Intent as EventIntent
import kotlinx.coroutines.*

private fun checkPreferenceListeners(context: Context) {
    val prefs = context.getSharedPreferences("listener_probe", Context.MODE_PRIVATE)
    val writer = context.applicationContext.getSharedPreferences("listener_probe", Context.MODE_PRIVATE)
    val other = context.getSharedPreferences("listener_other", Context.MODE_PRIVATE)
    require(writer.edit().clear().putStringSet("days", setOf("Mon", "Tue")).commit())
    other.edit().clear().apply()
    var enabled = false
    var result: String? = null
    var updates = 0
    var sonarChanges = 0
    val auto = SharedPreferences.OnSharedPreferenceChangeListener { p, _ ->
        enabled = p.contains("since")
        updates++
    }
    val backup = SharedPreferences.OnSharedPreferenceChangeListener { _, _ ->
        result = prefs.getString("result", null)
    }
    val sonar = SharedPreferences.OnSharedPreferenceChangeListener { _, key ->
        if (key == "sonar") sonarChanges++
    }
    prefs.registerOnSharedPreferenceChangeListener(auto)
    writer.registerOnSharedPreferenceChangeListener(auto)
    prefs.registerOnSharedPreferenceChangeListener(backup)
    prefs.registerOnSharedPreferenceChangeListener(sonar)
    other.edit().putBoolean("sonar", true).apply()
    require(updates == 0 && sonarChanges == 0)
    writer.edit().putLong("since", 1L).putString("result", "ok").putBoolean("sonar", true).apply()
    require(enabled && result == "ok" && updates == 3 && sonarChanges == 1)
    require(writer.edit().putLong("since", 1L).putStringSet("days", setOf("Tue", "Mon"))
        .putBoolean("sonar", false).putBoolean("sonar", true).remove("absent").commit())
    require(updates == 3 && sonarChanges == 1)
    writer.unregisterOnSharedPreferenceChangeListener(backup)
    require(prefs.edit().remove("since").remove("result").commit())
    require(!enabled && result == "ok" && updates == 5)
    writer.edit().clear().putBoolean("sonar", true).apply()
    require(updates == 6 && sonarChanges == 1)
    prefs.unregisterOnSharedPreferenceChangeListener(auto)
    prefs.unregisterOnSharedPreferenceChangeListener(auto)
    writer.edit().remove("sonar").apply()
    require(updates == 6 && sonarChanges == 2)
    prefs.unregisterOnSharedPreferenceChangeListener(sonar)
    other.edit().clear().apply()
}

private fun checkDispatch(context: Context) {
    val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    val prefs = context.getSharedPreferences("dispatch", Context.MODE_PRIVATE)
    var entered = false
    scope.launch {
        entered = true
        delay(10L)
        require(prefs.edit().putBoolean("resumed", isActive).commit())
    }
    require(entered)
    var posted = false
    scope.launch(Dispatchers.Main) {
        posted = true
        require(prefs.edit().putBoolean("posted", true).commit())
    }
    require(!posted)
    val waiting = CompletableDeferred<Boolean>()
    scope.launch {
        var cleaned = false
        val result = withTimeoutOrNull(10L) {
            try { waiting.await() } finally { cleaned = !isActive }
        }
        require(result == null && cleaned && isActive && waiting.isActive)
        require(waiting.complete(true))
        require(prefs.edit().putBoolean("timeout", waiting.await()).commit())
    }
}

fun main() {
    val context: Context = ProbeApp()
    require(context.packageName == "org.ziranlang.kotlincontext.test")
    val explicit = EventIntent(context, ProbeApp::class.java).putExtra("id", 7)
    require(explicit.component!!.packageName == context.packageName)
    require(explicit.component!!.className == "xyz.waozi.sleep.ProbeApp")
    require(explicit.action == null && explicit.getIntExtra("id", 0) == 7)
    require(explicit.getStringExtra("sequence").orEmpty() == "")
    explicit.putExtra("sequence", "024")
    require(explicit.getStringExtra("sequence").orEmpty() == "024")
    var conflictRejected = false
    try { context.sendBroadcast(explicit.setPackage("org.ziranlang.invalid")) }
    catch (e: IllegalArgumentException) { conflictRejected = true }
    require(conflictRejected)
    checkPreferenceListeners(context)
    checkDispatch(context)
    checkBluetooth(context)
    checkAudio(context)
    checkRecordings(context)
    val channel = AutomationChannel.BROADCAST
    val events = setOf(AutomationEvent.ALARM_ALERT_START, AutomationEvent.ALARM_ALERT_DISMISS)
    val rule = AutomationRule(channel, "org.ziranlang.kotlincontext.test", events, true)
    Automation.save(context, rule)
    require(Automation.read(context, channel) == rule)
    val stored = Automation.read(context, channel)
    require(stored.allows(AutomationEvent.ALARM_ALERT_START))
    var rejected = false
    try { context.sendBroadcast(EventIntent("org.ziranlang.kotlincontext.TYPES")) }
    catch (e: IllegalArgumentException) { rejected = true }
    require(rejected)
    Events.broadcast(context, stored, AutomationMessage(AutomationEvent.ALARM_ALERT_START, 1777000555000L))
    val extra: EventIntent = EventIntent("org.ziranlang.kotlincontext.TYPES").setPackage(stored.target)
    extra.putExtra("minute", 42).putExtra("minute", 360).putExtra("enabled", true)
    extra.putExtra("label", "ñ 🌙").putExtra("smallLong", 1L)
    context.sendBroadcast(extra)
    val settings = context.options
    require(settings.getString("native", null) == "from Android")
    val edit = settings.edit().clear().putInt("minute", 360).putFloat("Rain", .75f)
    require(edit.putLong("since", 1777000555000L).putString("name", "ñ 🌙").commit())
    require(settings.gain() == .75f)
    require(settings.getString("name", null) == "ñ 🌙")
    require(settings.getLong("since", 0L) == 1777000555000L)
    require(settings.getInt("minute", -1) == 360)
    edit.remove("minute").apply()
    require(!settings.contains("minute"))
    require(settings.getInt("minute", -1) == -1)
    require(settings.getBoolean("missing", true))
    require(context.getDatabasePath("probe.db").name == "probe.db")
    Automation.save(context, AutomationRule(channel))
    require(Automation.read(context, channel) == AutomationRule(channel))
    require(settings.edit().clear().commit())
    require(settings.edit().putString("status", "complete").putInt("minute", 360)
        .putLong("since", 1777000555000L).putFloat("Rain", .75f)
        .putStringSet("events", setOf("START", "STOP")).putBoolean("verified", true).commit())
    println("PASS Android private preferences")
}
