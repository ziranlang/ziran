import java.io.ByteArrayOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream

fun main() {
    val bytes = ByteArrayOutputStream()
    java.util.zip.ZipOutputStream(bytes).use { zip ->
        zip.putNextEntry(java.util.zip.ZipEntry("ignored.json"))
        zip.write("[]".toByteArray())
        zip.putNextEntry(ZipEntry("reports/café.csv"))
        zip.write("!hello!".toByteArray(), 1, 5)
        zip.write(255)
        zip.closeEntry()
        zip.putNextEntry(ZipEntry("empty"))
    }
    val archive = bytes.toByteArray()
    println(archive.joinToString(","))
    ZipInputStream(archive.inputStream()).use { zip ->
        check(zip.nextEntry?.name == "ignored.json")
        check(zip.read() == 91)
        check(zip.nextEntry?.name == "reports/café.csv")
        val block = ByteArray(10)
        check(zip.read(block, 2, 5) == 5)
        check(block[2].toInt() == 104 && block[6].toInt() == 111)
        check(zip.read() == 255)
        check(zip.read() == -1)
        check(zip.nextEntry?.name == "empty")
        check(zip.read() == -1)
        check(zip.nextEntry == null)
    }
    val empty = ByteArrayOutputStream()
    ZipOutputStream(empty).close()
    java.util.zip.ZipInputStream(empty.toByteArray().inputStream()).use { zip ->
        check(zip.nextEntry == null)
    }
    println("zip OK")
}
