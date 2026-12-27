package xyz.waozi.sleep

import android.content.Context as AndroidContext
import android.content.Intent
import android.bluetooth.BluetoothManager as Manager
import android.content.pm.ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE as connectedDevice
import android.os.SystemClock.elapsedRealtime
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder.LITTLE_ENDIAN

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
    try { Intent(context, ProbeApp::class.java) }
    catch (e: IllegalStateException) { println("package unavailable") }
    try { context.noBackupFilesDir }
    catch (e: IOException) { println("files unavailable") }
    val intent = Intent("org.ziranlang.kotlincontext.TYPES").putExtra("smallLong", 1L)
    val forwarded = intent.getLongExtra("smallLong", -1L)
    intent.putExtra("forwarded", forwarded)
    check(intent.getLongExtra("forwarded", -1L) == 1L)
    intent.putExtra("due", 1777000555000L)
    intent.putExtra("forwarded", intent.getLongExtra("due", 0L))
    check(intent.getLongExtra("forwarded", -1L) == 1777000555000L)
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
    require(connectedDevice == 16)
    require(android.content.pm.PackageManager.PERMISSION_GRANTED == 0)
    require(android.Manifest.permission.BLUETOOTH_CONNECT == "android.permission.BLUETOOTH_CONNECT")
    try { context.getSystemService(Manager::class.java)?.adapter }
    catch (e: IllegalStateException) { println("Bluetooth unavailable") }
    try { elapsedRealtime() }
    catch (e: IllegalStateException) { println("clock unavailable") }
    val data = HeartNight(listOf(HeartPoint(1000L, 73), HeartPoint(1200L, 62),
        HeartPoint(1300L, 71), HeartPoint(1700L, 77), HeartPoint(2000L, 70)), null)
    require(chartIndices(data, 5000L, 1) == listOf(0, 1, 3, 4))
    println("heart chart")
    val stream = ByteArrayOutputStream()
    stream.write(ByteBuffer.allocate(2).putShort(258).array())
    stream.write(ByteBuffer.allocate(4).order(LITTLE_ENDIAN).putInt(-32768).array())
    stream.write(511)
    val copy = ByteArrayOutputStream()
    stream.writeTo(copy)
    stream.reset()
    require(stream.size() == 0 && copy.size() == 7)
    require(copy.toByteArray().joinToString(",") == "1,2,0,-128,-1,-1,-1")
    println("binary output")
}
