package xyz.waozi.sleep

import android.app.Application
import android.content.Context

class LinuxApp : Application()

fun main() {
    val context: Context = LinuxApp()
    println(context.packageName)
    println(context.getDatabasePath("probe.db").name)
    val prefs = context.getSharedPreferences("settings", Context.MODE_PRIVATE)
    val runs = prefs.getInt("runs", 0)
    println(runs)
    prefs.edit().putInt("runs", runs + 1).putString("note", "L'été 🌙")
        .putBoolean("on", true).putFloat("gain", .75f).putLong("since", 1777000555000L)
        .putStringSet("days", setOf("Mon", "Thu")).apply()
    val reader = context.applicationContext.getSharedPreferences("settings", Context.MODE_PRIVATE)
    require(reader.getInt("runs", 0) == runs + 1)
    require(reader.getString("note", null) == "L'été 🌙")
    require(reader.getBoolean("on", false))
    require(reader.getFloat("gain", 0f) == .75f)
    require(reader.getLong("since", 0L) == 1777000555000L)
    require(reader.getStringSet("days", null)!!.contains("Thu"))
    require(reader.edit().remove("on").commit())
    require(!prefs.contains("on"))
    println("saved")
}
