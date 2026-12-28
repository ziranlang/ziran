package probe

import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder

fun main() {
    val dir = java.io.File.createTempFile("logs", null)
    check(dir.delete() && dir.mkdir())
    try {
        val file = File.createTempFile("clip", ".wav", dir)
        check(file.length() == 0L)
        check(dir.list()!!.single() == file.name)
        val bytes = ByteArray(8201) { it.toByte() }
        file.outputStream().use { it.write(bytes) }
        val contents = file.readBytes()
        check(contents.size == 8201 && contents[8200].toInt() == 8)
        check(contents[8191].toInt() == -1)
        val wav = ByteBuffer.wrap(contents).order(ByteOrder.LITTLE_ENDIAN)
        check(wav.getShort(8191).toInt() == 255)
        file.inputStream().use { check(it.read() == 0) }
        val output = java.io.ByteArrayOutputStream()
        output.write(contents)
        val input = output.toByteArray().inputStream()
        check(input.read() == 0 && input.readBytes().size == 8200)
        check(input.read() == -1)
        val range = contents.inputStream(255, 2)
        check(range.read() == 255 && range.read() == 0 && range.read() == -1)
        java.io.RandomAccessFile(file, "rw").use { it.setLength(0L) }
        check(file.readBytes().size == 0)
        check(file.readLines().isEmpty())
        file.writeText("a\r\n\rb\nc\n")
        check(file.readLines() == listOf("a", "", "b", "c"))
        file.appendText("last")
        check(file.readLines().last() == "last")
    } finally {
        check(dir.deleteRecursively())
    }
    println("File streams passed")
}
