package xyz.waozi.sleep

class Stream(val number: Int) : AutoCloseable {
    override fun close() {
        println(number)
        if (number < 0) throw IllegalStateException("close")
    }
}

fun read(zipped: Boolean): Int {
    Stream(1).use { stream ->
        if (!zipped) return stream.number + 10
        Stream(2).use { zip -> return zip.number + 20 }
    }
}

fun closeDuringReturn(): Int {
    Stream(-1).use { return 17 }
}

fun failedRead() {
    try {
        Stream(-2).use { throw IllegalArgumentException("read") }
    } catch (e: IllegalArgumentException) {
        println(e.message)
        println(e.suppressed.size)
        println(e.suppressed[0].message)
    }
}

class Channel {
    fun write(v: Int) = write(v, 1)
    fun write(v: Int, d: Int) = v + d
    fun get() = 41
}

fun checkValue(value: Any?) {
    val entries = value as? Set<*> ?: emptySet<String>()
    println("${value is Set<*>}/${value is List<*>}/${entries.size}")
}

fun main() {
    println(read(false))
    println(read(true))
    println(Stream(3).use { return@use 42 })
    val none: Stream? = null
    println(none?.use { 20 } ?: 99)
    println(none.use { 30 })
    try {
        println(closeDuringReturn())
    } catch (e: IllegalStateException) {
        println(e.message)
    }
    failedRead()
    val instance = Channel()
    println(instance.write(instance.get()))
    println(instance.write(40, 7))
    checkValue(setOf(1, 2, 1))
    checkValue(listOf(1, 2, 1))
    checkValue(emptySet<Int>())
    checkValue(null)
    checkValue(listOf(1, 2, 1).toSet())
    for (label in listOf("START", "UNKNOWN", "END", "STOP", "START")) {
        val opening = when (label) {
            "START" -> true
            "END" -> false
            "STOP" -> break
            else -> continue
        }
        println(opening)
    }
}
