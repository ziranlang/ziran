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

class Grid(val rows: Int, val stride: Int = 5, val base: Int = 0) {
    private data class Point(val row: Int, val column: Int)
    operator fun get(row: Int, column: Int) = base + row * stride + column
    fun same() = Point(1, 2) == Point(1, 2)
}

fun offset(value: Int, stride: Int = 2, base: Int = 1) = value * stride + base

fun groups(): List<Set<Int>> = listOf(setOf(7))

class Writer {
    fun send(number: Int, value: String) = value
    fun send(number: Int, extra: Int = 2, sink: (Int) -> Unit) { sink(number + extra) }
}

fun main() {
    val writer = Writer()
    writer.send(4) { println(it) }
    println("one.two.three".substringBeforeLast("."))
    println(listOf<Short>(1, 2).toShortArray().joinToString())
    val names = listOf("a", "b")
    println((names + "c").joinToString())
    val nested = groups()
    for (item in nested[0]) println(item / 5)
    println(('1'..'3').joinToString())
    val grid = Grid(3, base = 10)
    println(grid[2, 3])
    println(grid.same())
    println(offset(2, base = 9))
    val seen = mutableSetOf<String>()
    repeat(2) { seen += "one" }
    println(seen.size)
    println(byteArrayOf(3, 4).copyOf(4).joinToString())
    println(listOf(1, 2, 3).filter { it > 1 } == listOf(2, 3))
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
