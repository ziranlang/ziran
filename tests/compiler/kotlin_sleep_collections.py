"""Compare Sleep's heart chart selection, goal streaks and card decks with Kotlin/JVM."""
import argparse
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_sleep import declaration, run_jvm


TRACE = '''
fun main() {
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
