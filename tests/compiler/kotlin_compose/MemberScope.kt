package probe

val night = 7

data class Night(val start: Long, val end: Long)

class Samples(private val night: Night) {
    private val values = sortedMapOf<String, MutableMap<Long, Int>>()

    fun add(name: String, time: Long, bpm: Int) {
        if (time < night.start || time >= night.end) return
        val points = values.getOrPut(name) { sortedMapOf() }
        points[time] = bpm
    }

    fun duration(night: Int) = night * 2
    fun offsets() = values.mapValues { (_, samples) ->
        samples.mapNotNull { (time, bpm) -> if (bpm > 0) time - night.start else null }
    }.filterValues { it.isNotEmpty() }
}

fun main() {
    val samples = Samples(Night(100, 200))
    samples.add("a", 90, 60)
    samples.add("a", 180, 62)
    samples.add("a", 120, 67)
    samples.add("a", 130, 0)
    check(samples.offsets()["a"].orEmpty() == listOf(20L, 80L))
    check(samples.offsets()["missing"].orEmpty().isEmpty())
    check(samples.duration(3) == 6)
    check(night == 7)
    println("Member scope passed")
}
