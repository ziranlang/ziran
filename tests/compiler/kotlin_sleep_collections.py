"""Compare Sleep's heart chart selection, goal streaks and card decks with Kotlin/JVM."""
import argparse
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_sleep import declaration, run_jvm


TRACE = '''
class Selector(val limit: Int) {
    fun accepts(value: Int) = value < limit
}
fun main() {
    val selector = Selector(3)
    val cursor = listOf(1, 2).iterator()
    while (cursor.hasNext()) println(cursor.next())
    try { cursor.next() } catch (e: NoSuchElementException) { println("end") }
    println(listOf(1, 2, 3).filter(selector::accepts).joinToString())
    println(listOf(1, 2, 1).groupingBy { it }.eachCount().values.joinToString())
    println(listOf(listOf(1), emptyList(), listOf(3, 4)).flatten().joinToString())
    println(listOf(2, 1).sorted() == listOf(1, 2))
    println(listOf(2, 1).sortedBy { it } == listOf(1, 2))
    println(listOf(2, 1).mapIndexed { i, n -> i + n } == listOf(2, 2))
    println(listOf(2, 1).map { it + 1 } + listOf(4) == listOf(3, 2, 4))
    println("a🌙b".reversed().dropLast(1))
    println("abc".dropLast(7).length)
    println(listOf(1, 2).dropLast(0) == listOf(1, 2))
    println(ShortArray(3) { 1 }.contentEquals(ShortArray(3) { 1 }))
    println(ShortArray(3).contentEquals(ShortArray(2)))
    println(Long.MAX_VALUE > Int.MAX_VALUE)
    println(Float.NaN.isFinite())
    println(IllegalArgumentException::class.java.name)
    val points = listOf(HeartPoint(100L, 72), HeartPoint(110L, 68), HeartPoint(125L, 70))
    for (offset in 90L..135L) println(nearestReading(points, offset))
    for (mask in 0..255) {
        val days = List<Boolean?>(8) { index -> if (index == 4) null else (mask and (1 shl index)) != 0 }
        val progress = GoalProgress(days)
        println("${progress.hits}/${progress.recorded}/${progress.best}")
        println(pairDeck(mask - 128).joinToString(""))
    }
    println(GoalProgress(emptyList()).best)
}
'''


def verify(root):
    package = root / 'src/main/java/xyz/waozi/sleep'
    body = ['package xyz.waozi.sleep', 'import kotlin.random.Random']
    for stem, anchor in [('Heart', 'internal data class HeartPoint('),
                         ('HealthHeart', 'internal fun nearestReading('),
                         ('Goals', 'internal data class GoalProgress('),
                         ('CardChallenges', 'internal fun pairDeck(')]:
        body.append(declaration((package / f'{stem}.kt').read_text().splitlines(), anchor))
    with tempfile.TemporaryDirectory() as temp, tempfile.TemporaryFile() as output:
        source = Path(temp) / 'SleepCollections.kt'
        source.write_text('\n'.join(body) + TRACE)
        run_jvm(source, Path(temp), output)
        output.seek(0)
        check([source], expected=output.read().decode())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('checkout', type=Path)
    verify(parser.parse_args().checkout)
