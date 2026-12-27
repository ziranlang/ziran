package xyz.waozi.sleep

import android.content.Context

fun main() {
    val context: Context = ProbeApp()
    val channel = AutomationChannel.BROADCAST
    val events = setOf(AutomationEvent.ALARM_ALERT_START, AutomationEvent.ALARM_ALERT_DISMISS)
    val rule = AutomationRule(channel, "org.example.receiver", events, true)
    Automation.save(context, rule)
    require(Automation.read(context, channel) == rule)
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
