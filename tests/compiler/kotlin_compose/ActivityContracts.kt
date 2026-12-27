package probe

import android.Manifest
import android.content.Intent
import android.media.RingtoneManager
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable
import java.time.LocalDate

@Composable
fun activityContracts(
    heartPermissions: Array<String>,
    onPermission: (Boolean) -> Unit,
    onPermissions: (Map<String, Boolean>) -> Unit,
    onDocument: (Uri?) -> Unit,
    onFolder: (Uri?) -> Unit,
    onSave: (Uri?) -> Unit,
    onRingtone: (Int, Intent?) -> Unit
): () -> Unit {
    val walking = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { allowed ->
        onPermission(allowed)
    }
    val permissions = rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {
        onPermissions(it)
    }
    val load = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { onDocument(it) }
    val choose = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { folder ->
        onFolder(folder)
    }
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/octet-stream")) {
        onSave(it)
    }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
        onRingtone(result.resultCode, result.data)
    }
    return {
        walking.launch(Manifest.permission.ACTIVITY_RECOGNITION)
        permissions.launch(heartPermissions)
        load.launch(arrayOf("*/*"))
        choose.launch(null)
        save.launch("Sleep-${LocalDate.now()}.sleep")
        picker.launch(Intent(RingtoneManager.ACTION_RINGTONE_PICKER).apply {
            putExtra(RingtoneManager.EXTRA_RINGTONE_TYPE, RingtoneManager.TYPE_ALARM)
            putExtra(RingtoneManager.EXTRA_RINGTONE_SHOW_SILENT, false)
        })
    }
}
