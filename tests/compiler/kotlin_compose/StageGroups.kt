data class Span(val kind: Int, val duration: Long)

private fun totals(observations: List<Span>) = observations.groupBy { it.kind }
    .mapValues { (_, group) -> group.sumOf { it.duration } }
    .filterValues { it > 0L }

fun main() {
    val observations = listOf(Span(6, 10L), Span(4, 4L), Span(6, 3L), Span(1, 0L))
    val sums = totals(observations)
    check(totals(observations)[6] == 13L)
    val restored = mutableListOf<Span>()
    check(restored.lastOrNull() == null)
    for (span in observations) restored += span
    check(restored.lastOrNull() == Span(1, 0L))
    check(restored == observations.map { Span(it.kind, it.duration) })
    check(sums.keys.joinToString(",") == "6,4")
    check(sums[6] == 13L)
    check(sums[1] == null)
    val lines = "a\rb\r\nc\n".lineSequence()
    check(lines.joinToString("|") == "a|b|c|")
    check(lines.joinToString("|") == "a|b|c|")
    val sources = "A1\r\nB2\nA3".lineSequence().associate { it.first() to it.last() }
    check(sources['A'] == '3')
    check(sources['B'] == '2')
    println("Stage groups passed")
}
