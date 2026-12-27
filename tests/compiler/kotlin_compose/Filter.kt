import java.io.InputStream

fun consume(input: InputStream): String {
    var remaining = 8196
    val filtered = object : java.io.FilterInputStream(input) {
        override fun read(bytes: ByteArray, off: Int, len: Int): Int {
            val count = super.read(bytes, off, len)
            if (count > 0) remaining -= count
            require(remaining >= 0)
            return count
        }
    }
    var result = ""
    filtered.bufferedReader().use { reader ->
        reader.forEachLine { line ->
            if (line.isBlank()) return@forEachLine
            result += line
        }
    }
    return result
}
fun main() {
    val mixed = object : java.io.FilterInputStream("A🌙\r\nB\rC".byteInputStream()) {
        override fun read(bytes: ByteArray, off: Int, len: Int): Int {
            return super.read(bytes, off, 1)
        }
    }
    mixed.bufferedReader().use { reader ->
        check(reader.read() == 65)
        check(reader.readLine() == "🌙")
        check(reader.readLine() == "B")
        check(reader.read() == 67)
        check(reader.read() == -1)
    }
    val body = "x".repeat(8191) + "é\r\nA"
    val stream = body.byteInputStream().buffered()
    stream.mark(4)
    check(stream.read() == 120)
    stream.reset()
    check(consume(stream) == "x".repeat(8191) + "éA")
    check(runCatching { consume((body + "x").byteInputStream()) }.isFailure)
    println("Filtered stream passed")
}
