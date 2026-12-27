package xyz.waozi.sleep

import android.Manifest.permission.*
import android.bluetooth.*
import android.content.Context
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.os.Build

// No scan, pairing or valid connection target.
fun checkBluetooth(context: Context) {
    val manager = context.getSystemService(BluetoothManager::class.java)
    val adapter = manager?.adapter
    val permission = if (Build.VERSION.SDK_INT >= 31) BLUETOOTH_CONNECT else BLUETOOTH
    val permitted = context.checkSelfPermission(permission) == PERMISSION_GRANTED
    if (adapter != null) {
        var rejected = false
        try { adapter.getRemoteDevice("invalid") } catch (e: IllegalArgumentException) { rejected = true }
        require(rejected)
    }
    val owner = Any()
    require(Heart.prefs(context).edit().putString("address", "invalid").commit())
    require(Heart.checkMonitor(context, owner))
    require(!Heart.checkMonitor(context, owner))
    val expected = if (permitted || Build.VERSION.SDK_INT < 31)
        "Check Bluetooth and reconnect your monitor." else "Allow Nearby devices to record heart rate."
    require(Heart.status.value?.message == expected)
    Heart.endCheck(owner)
    require(Heart.status.value == null)
    require(Heart.prefs(context).edit().clear().commit())
    val edit = context.getSharedPreferences("bluetooth_probe", Context.MODE_PRIVATE).edit()
    edit.putInt("sdk", Build.VERSION.SDK_INT).putBoolean("available", adapter != null)
    edit.putBoolean("permitted", permitted).putBoolean("enabled", permitted && adapter?.isEnabled == true)
    require(edit.putLong("elapsed", android.os.SystemClock.elapsedRealtime()).commit())
}
