package probe

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.DocumentsContract
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable

private val Context.backupTree: Uri?
    get() = getSharedPreferences("diary_backups", Context.MODE_PRIVATE)
        .getString("tree", null)?.let(Uri::parse)

private fun Uri.folderDocument(): Uri =
    DocumentsContract.buildDocumentUriUsingTree(this, DocumentsContract.getTreeDocumentId(this))

private class PickSnapshot : ActivityResultContracts.OpenDocument() {
    override fun createIntent(context: Context, input: Array<String>): Intent =
        super.createIntent(context, input).apply {
            context.backupTree?.let { putExtra(DocumentsContract.EXTRA_INITIAL_URI, it.folderDocument()) }
        }
}

@Composable
fun customDocument(restore: (Uri?) -> Unit): () -> Unit {
    val pick = rememberLauncherForActivityResult(PickSnapshot()) { restore(it) }
    return { pick.launch(arrayOf("*/*")) }
}
