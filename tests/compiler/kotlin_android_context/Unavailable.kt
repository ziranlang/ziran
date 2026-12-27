package xyz.waozi.sleep

import android.content.Context as AndroidContext
import android.content.Intent
import java.io.IOException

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
    try { context.noBackupFilesDir }
    catch (e: IOException) { println("files unavailable") }
    val intent = Intent("org.ziranlang.kotlincontext.TYPES").putExtra("smallLong", 1L)
    println(intent.getLongExtra("smallLong", -1L))
    println(intent.getIntExtra("smallLong", -1))
    intent.removeExtra("smallLong")
    println(intent.hasExtra("smallLong"))
    try {
        val rule = AutomationRule(AutomationChannel.BROADCAST, "org.ziranlang.kotlincontext.test")
        Events.broadcast(context, rule, AutomationMessage(null, 1L))
    } catch (e: IllegalStateException) { println("broadcast unavailable") }
    try { context.sendBroadcast(android.content.Intent("org.ziranlang.kotlincontext.TYPES")) }
    catch (e: IllegalArgumentException) { println("package required") }
}
