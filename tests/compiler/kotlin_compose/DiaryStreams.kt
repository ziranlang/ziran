package probe

import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.io.OutputStream

fun writeLines(output: OutputStream, entries: List<String>) {
    output.bufferedWriter().use { writer ->
        writer.appendLine("Sleep diary 1")
        for (row in entries) writer.appendLine(row)
    }
}

fun readLines(input: InputStream): List<String> = input.bufferedReader().use { reader ->
    require(reader.readLine() == "Sleep diary 1")
    var size = 0L
    reader.lineSequence().mapIndexed { index, line ->
        size += line.length
        require(size <= 16_000_000)
        "$index/$line"
    }.toList()
}

fun main() {
    val bytes = ByteArrayOutputStream()
    writeLines(bytes, listOf("月", "", "Noche · 🌙"))
    check(bytes.toString("UTF-8") == "Sleep diary 1\n月\n\nNoche · 🌙\n")
    check(readLines(ByteArrayInputStream(bytes.toByteArray())) == listOf("0/月", "1/", "2/Noche · 🌙"))
    check(readLines("Sleep diary 1\r\nfirst\rsecond\nthird".byteInputStream()) ==
        listOf("0/first", "1/second", "2/third"))
    check(readLines("Sleep diary 1".byteInputStream()).isEmpty())
    val wrongHeader = runCatching { readLines("Sleep diary 2\n".byteInputStream()) }
    check(wrongHeader.exceptionOrNull() is IllegalArgumentException)
    println("Diary streams passed")
}
