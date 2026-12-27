"""Compare Sleep's Wake data class transitions against the Kotlin compiler."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

from kotlin_sleep import ROOT, run_jvm

TRACE = '''
data class Note(val id: Int, val label: String? = "old", val count: Int = 0)
fun record(value: Int): Int { println(value); return value }
fun checkDays(valid: Boolean): Long {
    if (valid) return 42L
    error("Invalid repeat days")
}
fun serializable(value: Any?): Boolean = value is java.io.Serializable
fun marked(wake: Wake): java.io.Serializable = wake
fun main() {
    try {
        println(checkDays(false))
    } catch (e: IllegalStateException) {
        println(e.message)
    }
    val note = Note(count = record(2), id = record(1))
    val changed = note.copy(count = record(4), label = null, id = record(3))
    println(changed.id)
    println(changed.label)
    println(changed.count)
    println(note.label)
    val wake = Wake(7, 480, checkMinutes = 3, halveSnooze = true, snoozeBudgetMinutes = 14)
    println(marked(wake) === wake)
    println(serializable(wake))
    println(serializable(note))
    println(serializable(null))
    val used = wake.consumed(200L, 199L)
    println(used.enabled)
    println(used.skipUntil)
    println(used.afterDismiss(100L, 300L) == null)
    println(used.afterDismiss(200L, 300L)?.checkAt)
    val later = used.snoozed(200L, 300L)
    println(later?.snooze)
    println(later?.snoozeCount)
    println(later?.nextSnoozeMinutes)
    println(wake.snooze)
    println(wake.enabled)
    val weekly = wake.copy(days = 5, snoozeLimit = 0)
    println(weekly.consumed(200L, 210L).enabled)
    println(weekly.canSnooze)
}
'''


def program(app):
    text = (app / 'src/main/java/xyz/waozi/sleep/Model.kt').read_text()
    # Isolate the pure alarm transitions from Room and calendar scheduling.
    start = text.index('data class Wake(')
    wake = text[start:text.index('    val time\n', start)]
    wake = re.sub(r'@PrimaryKey |@ColumnInfo\([^)]*\) ', '', wake)
    wake += text[text.index('    fun consumed(', start):text.index('    fun accepts(', start)]
    wake += text[text.index('    fun snoozed(', start):text.index('    fun next(', start)]
    return 'package xyz.waozi.sleep\n' + wake + '}\n' + TRACE


def check(app):
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        directory = Path(tmp)
        source = directory / 'SleepAlarm.kt'
        source.write_text(program(app))
        image = directory / 'alarm.zx'
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image], cwd=ROOT,
                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), check=True, timeout=60)
        actual = subprocess.check_output([ROOT / 'build/ziran-run', image], cwd=ROOT, timeout=60)
        run_jvm(source, directory, output)
        output.seek(0)
        expected = output.read()
        if actual != expected:
            raise ValueError(f'JVM {expected!r} ZX {actual!r}')
        print('Alarm copies, dismissal, consumption and snoozes matched Kotlin/JVM')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    check(parser.parse_args().sleep.resolve())
