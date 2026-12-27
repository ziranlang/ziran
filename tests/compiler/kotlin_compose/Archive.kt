package probe

import java.io.InputStream
import java.util.zip.ZipInputStream

fun readArchive(input: InputStream): String {
    input.buffered().use { stream ->
        stream.mark(4)
        val archive = stream.read() == 0x50 && stream.read() == 0x4b && stream.read() == 3 && stream.read() == 4
        stream.reset()
        if (!archive) return stream.bufferedReader().use { it.readLine() ?: error("Empty file") }
        ZipInputStream(stream).use { zip ->
            val block = ByteArray(8192)
            var remaining = 65536
            while (true) {
                val entry = zip.nextEntry ?: error("Missing CSV")
                if (entry.name == "sleep-export.csv") {
                    val limited = object : java.io.FilterInputStream(zip) {
                        override fun read(bytes: ByteArray, off: Int, len: Int): Int {
                            val count = super.read(bytes, off, len)
                            if (count > 0) remaining -= count
                            require(remaining >= 0)
                            return count
                        }
                    }
                    return limited.bufferedReader().use { it.readLine() ?: error("Empty CSV") }
                }
                while (true) {
                    val count = zip.read(block)
                    if (count < 0) break
                    remaining -= count
                    require(remaining >= 0)
                }
            }
        }
    }
}

fun main() {}
