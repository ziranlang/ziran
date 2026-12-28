package xyz.waozi.sleep
import android.app.Application
import android.content.Context
import android.bluetooth.*
import android.bluetooth.le.*
import android.os.ParcelUuid
import java.util.UUID

fun search(adapter: BluetoothAdapter) {
    val scanner = adapter.bluetoothLeScanner ?: return
    val callback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            println(result.device.address)
            println(result.scanRecord?.deviceName ?: result.device.name ?: "Heart monitor")
        }
        override fun onScanFailed(errorCode: Int) { println(errorCode) }
    }
    val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(UUID.fromString("0000180d-0000-1000-8000-00805f9b34fb"))).build()
    scanner.startScan(listOf(filter), ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), callback)
    scanner.stopScan(callback)
}
class ProbeApp : Application()

fun main(): Int {
    val uuid = UUID.fromString("0000180d-0000-1000-8000-00805f9b34fb")
    val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(uuid)).build()
    check(filter.serviceUuid?.uuid == uuid)
    val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
    val context: Context = ProbeApp()
    val disabled = androidx.core.location.LocationManagerCompat.isLocationEnabled(
        context.getSystemService(android.location.LocationManager::class.java)!!
    ).not()
    return settings.scanMode + if (disabled) 0 else 1
}
