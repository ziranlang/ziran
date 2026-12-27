package xyz.waozi.sleep

import android.content.Context as AndroidContext

fun main() {
    val context: AndroidContext = ProbeApp()
    println(context.app === context)
    println(AndroidContext.MODE_PRIVATE)
    try { context.getSharedPreferences("probe", 1) }
    catch (e: SecurityException) { println("private mode") }
    try { Automation.read(context, AutomationChannel.BROADCAST) }
    catch (e: IllegalStateException) { println("read failed") }
    try { context.options.edit().putInt("minute", 360).apply() }
    catch (e: IllegalStateException) { println("apply failed") }
    try { context.options.edit().clear().commit() }
    catch (e: IllegalStateException) { println("commit failed") }
    try { context.getDatabasePath("probe.db") }
    catch (e: IllegalStateException) { println("database failed") }
}
