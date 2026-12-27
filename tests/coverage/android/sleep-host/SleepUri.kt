import android.net.Uri

fun backupTree(stored: String?): Uri? = stored?.let(Uri::parse)

fun printTree(stored: String?) {
    val tree = backupTree(stored)
    if (tree == null) {
        println("null")
        return
    }
    println(tree.scheme)
    println(tree.authority)
    println(tree.path)
    println(tree.lastPathSegment)
    println(tree.toString())
}

fun main() {
    printTree("content://com.android.externalstorage.documents/tree/primary%3ASleep%2FNight%20Logs")
    printTree("content://com.android.externalstorage.documents/tree/1234-ABCD%3ASleep%2BA%252FB")
    printTree(null)
}
