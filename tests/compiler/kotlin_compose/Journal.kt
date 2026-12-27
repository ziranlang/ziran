import org.json.JSONObject

private fun java.io.BufferedReader.verifyCharacters() {
    check(read() == 'A'.code)
    check(readLine() == "月")
    check(read() == 55356)
    check(read() == 57113)
    check(read() == '\n'.code)
    check(read() == -1)
    check(readLine() == null)
}

fun main() {
    val fields = listOf("1", "1761234567890", "-2", "1.5", "2147483648", "9223372036854775808")
    check(fields[1].toLong() == 1761234567890L)
    check(fields[2].toInt() == -2)
    check(runCatching { fields[3].toInt() }.isFailure)
    check(runCatching { fields[4].toInt() }.isFailure)
    check(runCatching { fields[5].toLong() }.isFailure)
    check(fields[3].toDouble().isFinite())
    check(!"Infinity".toDouble().isFinite())
    "A月\r\n🌙\n".byteInputStream().bufferedReader().use { it.verifyCharacters() }
    val line = JSONObject().put("entries", 1).put("start", 1761234567890L).put("rating", 3).put("sonar", true).put("note", "月 · 🌙").toString()
    val item = JSONObject(line)
    check(item.has("entries"))
    val count = item.get("entries")
    check(count is Int && count == 1)
    check(item.getLong("start") == 1761234567890L)
    check(item.getInt("rating") == 3)
    check(item.optBoolean("sonar", false))
    check(!item.optBoolean("missing", false))
    check(item.getString("note") == "月 · 🌙")
    check(runCatching { item.getLong("absent") }.isFailure)
    println("Diary JSON passed")
}
