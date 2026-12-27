"""Compare Sleep's seeded alarm math and random selection with Kotlin/JVM."""
import argparse
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_sleep import run_jvm


def verify(root):
    package = root / 'src/main/java/xyz/waozi/sleep'
    focus = (package / 'FocusChallenges.kt').read_text()
    equation = focus[focus.index('internal data class Equation'):focus.index('@Composable')]
    rules = (package / 'ChallengeRules.kt').read_text()
    total = next(line for line in rules.splitlines() if line.startswith('internal fun challengeSum('))
    with tempfile.TemporaryDirectory() as temp, tempfile.TemporaryFile() as output:
        source = Path(temp) / 'Challenges.kt'
        source.write_text('package xyz.waozi.sleep\nimport kotlin.random.Random\nimport kotlin.math.*\n' + equation + total + '''
fun main() {
    val values = listOf(0f, 7f, 12f)
    val old = listOf(3f, 3f, 12f)
    val delta = sqrt((0..2).sumOf { (values[it] - old[it]).toDouble().pow(2) }).toFloat()
    require(delta == 5f)
    require(listOf(1L, 2L, 3L).sumOf { it } == 6L)
    require((3..2).sumOf { it.toDouble() } == 0.0)
    for (seed in -128..127) {
        val e = equation(seed)
        println(e.expression)
        println(e.result)
        val rng = Random(seed)
        val choices = listOf(1, 2, 3, 4, 5)
        println(choices.shuffled(rng).joinToString(""))
        println(choices.joinToString(""))
        println(choices.random(rng))
        println((12..69).random(rng))
        println(rng.nextInt(1))
        println(rng.nextInt(1073741825))
        println(rng.nextInt(-2000000000, 2000000000))
        val sum = challengeSum()
        require(sum.first in 12..69 && sum.second in 11..29)
        require(kotlin.random.Random.nextInt(1, 99) in 1..98)
    }
    try { Random(1).nextInt(0) } catch (e: IllegalArgumentException) { println("invalid bound") }
    try { (3..2).random() } catch (e: NoSuchElementException) { println("empty") }
}
''')
        run_jvm(source, Path(temp), output)
        output.seek(0)
        reference = output.read().decode()
        if len(reference.splitlines()) != 256 * 9 + 2:
            raise RuntimeError('Incomplete Kotlin/JVM challenge output')
        check([source], expected=reference)
        print('PASS 256 Sleep equations, random draws, shuffles and invalid bounds')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    verify(parser.parse_args().sleep.resolve())
