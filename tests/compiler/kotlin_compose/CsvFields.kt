package probe

import java.io.BufferedReader

private fun BufferedReader.fields(): List<String>? {
    val fields = mutableListOf<String>()
    var ch = read()
    if (ch == -1) return null
    while (true) {
        val value = StringBuilder()
        while (ch != -1 && ch != ','.code && ch != '\n'.code) {
            value.append(ch.toChar())
            ch = read()
        }
        fields.add(value.toString())
        if (ch != ','.code) return fields
        ch = read()
    }
}

fun main() {
    val schema = listOf("sid", "start", "stop", "rating", "comment")
    "\uFEFFsid,start,stop,rating\n1,10,20,4\n2,20,30,5,夜".byteInputStream().bufferedReader().use { reader ->
        val header = requireNotNull(reader.fields())
        check(header.first().removePrefix("\uFEFF") == schema.first())
        check(header.drop(1) == schema.take(header.size).drop(1))
        val comments = mutableListOf<String>()
        while (true) {
            val values = reader.fields() ?: break
            comments.add(values.getOrNull(4).orEmpty())
        }
        check(comments == listOf("", "夜"))
    }
    check(runCatching { schema.drop(-1) }.isFailure)
    check("night.csv".removeSuffix(".csv") == "night")
    check("night".take(2) == "ni")
    println("CSV fields passed")
}
