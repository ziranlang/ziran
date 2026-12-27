"""Check Sleep's actual alarm groups and the ordered maps used for event lookup."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declaration, run_jvm

TRACE = r'''
fun lookup(values: Map<String, Int>, key: String): Int? = values.get(key)
fun readings(): Map<String, Int> = mapOf("signal" to 12)
fun main() {
    for ((title, choices) in challengeGroups) {
        println(title + "=" + choices.joinToString("|"))
    }
    println(challengeGroups.getValue("Get moving").size)
    println(challengeGroups["missing"] == null)
    val states = mapOf("REM" to 1, "Light" to 2, "REM" to 3)
    println(states.keys.joinToString("|"))
    println(states.values.joinToString("|"))
    println(states["REM"])
    println(lookup(states, "REM"))
    println(lookup(states, "missing"))
    println(readings()["signal"])
    println(mapOf("x" to 7)["x"])
    val saved = states.toMap()
    println(saved["Light"])
    println(states.entries.map { it.key }.joinToString("|"))
    try {
        println(states.getValue("missing"))
    } catch (e: NoSuchElementException) {
        println(e.message)
    }
    val tagged = mutableMapOf<String, MutableList<Long>>()
    var calls = 0
    for (tag in listOf("a", "b", "a")) {
        tagged.getOrPut(tag) { calls++; mutableListOf() }.add(30L)
    }
    println(calls)
    for ((tag, values) in tagged) println(tag + "=" + values.joinToString("/"))
    val counts = sortedMapOf<Long, Int>()
    for (time in listOf(500L, 90L, 500L, 1000L)) {
        counts[time] = counts.getOrDefault(time, 0) + 1
    }
    for ((time, count) in counts) println("$time=$count")
    println(counts.remove(90L))
    println(90L !in counts)
    val nullable = mutableMapOf<String, Int?>("empty" to null)
    println(nullable.getValue("empty"))
    println(nullable.getOrPut("empty") { 23 })
    println(nullable.getOrPut("empty") { 99 })
}
'''


def program(app):
    lines = (app / 'src/main/java/xyz/waozi/sleep/ChallengeRules.kt').read_text().splitlines()
    start = lines.index('internal val challengeGroups = linkedMapOf(')
    end = lines.index(')', start) + 1
    return '\n'.join(['package xyz.waozi.sleep', declaration(lines, 'internal val scanChallenges ='),
                      *lines[start:end], TRACE])


def check(app):
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        directory = Path(tmp)
        source = directory / 'SleepMaps.kt'
        source.write_text(program(app))
        run_jvm(source, directory, output)
        output.seek(0)
        expected = output.read()
        image = directory / 'maps.zx'
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image], cwd=ROOT,
                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), check=True, timeout=60)
        actual = subprocess.check_output([ROOT / 'build/ziran-run', image], cwd=ROOT, timeout=60)
        if actual != expected:
            raise ValueError(f'JVM {expected!r} ZX {actual!r}')
        print('Sleep challenge groups and map operations matched Kotlin/JVM')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    check(parser.parse_args().sleep.resolve())
