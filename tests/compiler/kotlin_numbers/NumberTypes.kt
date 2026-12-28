/* Whole-number arithmetic keeps its Kotlin type through calls, collections and private
 * constants, and a member wins over an extension of the same name. */
package xyz.waozi.sleep

import java.time.LocalDate

private const val rate = 22050

data class Span(val start: Long, val end: Long) {
    fun length(): Long = end - start
}

class Note(val text: String)

enum class Section(val group: String) {
    First("one"),
    Second("two");

    fun matches(query: String) = group.contains(query)
}

class Mix(val wind: Float, val surf: Float)

fun Note.matches(query: String) = text.startsWith(query)
fun Span.minutes(): Long = (end - start) / 60
fun half(span: Span): Long {
    val longest = listOf(span).maxByOrNull { it.end - it.start } ?: return 0L
    return longest.start + (longest.end - longest.start) / 2
}
fun mean(totals: List<Long>): Long {
    val logged = totals.filter { it > 0 }
    return logged.sum() / logged.size
}
fun gap(board: String): Int {
    val gap = board.indexOf(' ')
    return gap / 3
}
fun chosen(long: Boolean, span: Span): Long {
    val value = if (long) span.length() else 0L
    return value / 2
}

fun main() {
    val span = Span(1L, 402L)
    println(span.minutes() / 4)
    println(half(span))
    println(chosen(true, span))
    println(mean(listOf(5L, 6L, 0L)))
    println(gap("abcd ef"))
    println(rate / 4)
    println(ShortArray(rate / 4) { it.toShort() }.size)
    println(listOf(span, span).sumOf { it.end } / 5)

    val mix = Mix(.22f, .8f)
    for ((label, value) in listOf("Wind" to mix.wind, "Surf" to mix.surf)) println("$label ${(value * 100).toInt()}")
    for ((step, arrow) in listOf(7 to "x", 9 to "y")) println("$arrow ${step / 2}")

    println(Section.entries.filter { it.matches("w") }.size)
    println(listOf(Note("wide"), Note("low")).count { it.matches("w") })

    println(LocalDate.of(2026, 12, 27).monthValue - 1)
    println(listOf(span).asSequence().minByOrNull { it.start }?.end)
    println(0b10110.countOneBits() / 2)
    val address: String? = "AA:BB:CC"
    println(address?.takeLast(5))
    val none: List<Int>? = null
    println(none.isNullOrEmpty())
}
