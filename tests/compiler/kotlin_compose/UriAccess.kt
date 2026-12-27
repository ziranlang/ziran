package probe

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import androidx.activity.result.contract.ActivityResultContracts
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream

private const val ACCESS = Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION

private fun Uri.folderDocument(): Uri =
    DocumentsContract.buildDocumentUriUsingTree(this, DocumentsContract.getTreeDocumentId(this))

private fun Context.hasAccess(tree: Uri) = contentResolver.persistedUriPermissions.any {
    it.uri == tree && it.isReadPermission && it.isWritePermission
}

private fun Context.displayName(uri: Uri): String =
    contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use {
        if (it.moveToFirst()) it.getString(0) else null
    } ?: throw IOException()

fun Context.releaseTree(tree: Uri) {
    if (contentResolver.persistedUriPermissions.any { it.uri == tree }) {
        contentResolver.releasePersistableUriPermission(tree, ACCESS)
    }
}

fun Context.enableTree(tree: Uri): String {
    contentResolver.takePersistableUriPermission(tree, ACCESS)
    try {
        if (!hasAccess(tree)) throw SecurityException()
        val folder = tree.folderDocument()
        val flags = DocumentsContract.Document.COLUMN_FLAGS
        val writable = contentResolver.query(folder, arrayOf(flags), null, null, null)?.use {
            it.moveToFirst() && it.getInt(0) and DocumentsContract.Document.FLAG_DIR_SUPPORTS_CREATE != 0
        }
        if (writable != true) throw SecurityException()
        return displayName(folder)
    } catch (failure: Exception) {
        releaseTree(tree)
        throw failure
    }
}

fun Context.saveSnapshot(tree: Uri, name: String, write: (OutputStream) -> Unit, verify: (InputStream) -> Unit) {
    if (!hasAccess(tree)) throw SecurityException()
    val document = DocumentsContract.createDocument(
        contentResolver, tree.folderDocument(), "application/octet-stream", name
    ) ?: throw IOException()
    write(contentResolver.openOutputStream(document, "w") ?: throw IOException())
    verify(contentResolver.openInputStream(document) ?: throw IOException())
}

fun Context.exportDiary(uri: Uri, write: (OutputStream) -> Unit, verify: (InputStream) -> Unit) {
    write(requireNotNull(contentResolver.openOutputStream(uri, "wt")))
    verify(requireNotNull(contentResolver.openInputStream(uri)))
}

fun Context.restoreDiary(uri: Uri, read: (String, InputStream) -> Unit) {
    read(displayName(uri), requireNotNull(contentResolver.openInputStream(uri)))
}

class PickSnapshot(private val savedTree: String?) : ActivityResultContracts.OpenDocument() {
    override fun createIntent(context: Context, input: Array<String>): Intent =
        super.createIntent(context, input).apply {
            savedTree?.let(Uri::parse)?.let {
                putExtra(DocumentsContract.EXTRA_INITIAL_URI, it.folderDocument())
            }
        }
}
