/* Dates and times expose their parts as Kotlin properties. */
package xyz.waozi.sleep

import java.time.*

private val epoch = LocalDate.of(1970, 1, 1).atStartOfDay().toInstant(ZoneOffset.UTC).toEpochMilli()

fun clock(ms: Long) = Instant.ofEpochMilli(ms).atZone(ZoneOffset.UTC).toLocalTime()
data class Nap(val id: Int, val minute: Int, val label: String)

fun main() {
    println(epoch)
    println(LocalTime.MIDNIGHT == LocalTime.of(0, 0))
    println(LocalTime.MIN == clock(0L))
    println(LocalTime.NOON == LocalTime.ofSecondOfDay(43200L))
    println(parts(LocalTime.MAX))
    println(LocalTime.MAX.nano)
    println(LocalTime.MIDNIGHT.toSecondOfDay() - LocalTime.of(23, 47).toSecondOfDay())
    for (minutes in listOf(15, 90)) {
        val due = 1798436871303L + minutes * 60000L
        val time = clock(due)
        val nap = Nap(7, time.hour * 60 + time.minute, "$minutes min nap")
        println("${nap.minute} ${nap.label} ${time.second} ${time.nano}")
        val zoned = Instant.ofEpochMilli(due).atZone(ZoneOffset.UTC)
        println("${zoned.year} ${zoned.monthValue} ${zoned.dayOfMonth} ${zoned.hour} ${zoned.minute} ${zoned.second}")
        val local = zoned.toLocalDateTime()
        println("${local.year} ${local.hour / 5} ${local.minute / 7} ${zoned.toLocalDate().year / 1000}")
        println(parts(time))
        println(when (time.hour) { in 0..5 -> "night"; else -> "day" })
    }
}

fun parts(time: LocalTime) = "${time.hour / 5} ${time.minute / 7} ${time.second / 10}"
