package probe

import android.Manifest.permission.*
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.content.pm.PackageManager.PERMISSION_GRANTED
import android.os.Build
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.*
import androidx.compose.ui.platform.LocalContext

// Sleep's Heart.kt permission list and HeartSettings.kt launcher callbacks.
internal val heartPermissions get() = if (Build.VERSION.SDK_INT >= 31) arrayOf(BLUETOOTH_SCAN, BLUETOOTH_CONNECT)
    else arrayOf(ACCESS_FINE_LOCATION)

@Composable
fun heartLaunch(tracking: Boolean): () -> Unit {
    val context = LocalContext.current
    val adapter = remember { context.getSystemService(BluetoothManager::class.java)?.adapter }
    var search by remember { mutableStateOf<Any?>(null) }
    val scanning = search != null
    var message by remember { mutableStateOf<String?>(null) }
    val enableBluetooth = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) {
        if (it.resultCode == android.app.Activity.RESULT_OK && !tracking) search = Any()
        else message = "Bluetooth must be on to find your monitor."
    }
    val permissions = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        if (heartPermissions.any { context.checkSelfPermission(it) != PERMISSION_GRANTED }) {
            message = "Allow Bluetooth discovery in app permissions to find a monitor."
        } else if (!tracking) {
            try {
                if (adapter?.isEnabled == true) search = Any()
                else enableBluetooth.launch(android.content.Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE))
            } catch (_: SecurityException) {
                message = "Check Bluetooth permissions in Android settings."
            } catch (_: android.content.ActivityNotFoundException) {
                message = "Turn on Bluetooth in Android settings to find your monitor."
            }
        }
    }
    return {
        if (scanning) search = null else permissions.launch(heartPermissions)
    }
}
