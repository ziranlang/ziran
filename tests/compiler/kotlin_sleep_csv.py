"""Compare Sleep's lazy CSV column reader and event selection with Kotlin/JVM."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declaration, run_jvm


TRACE = r'''
fun dump(line: String) {
    val result = columns(line)
    val values = result.iterator()
    try {
        while (values.hasNext()) {
            check(values.hasNext())
            println("field=" + values.next())
        }
        check(!values.hasNext())
        println(result.toList().joinToString("|"))
    } catch (e: IllegalArgumentException) {
        println("malformed")
    }
}
fun main() {
    dump("")
    dump(",a,,")
    dump("a,\"one, two\",\"\"\"quoted\"\"\",z")
    dump("\"\",café,mañana")
    dump("ok,\"not closed")
    dump("ok,\"bad\"tail")
    val once = columns("one,two").iterator().asSequence()
    println(once.toList().joinToString("|"))
    try {
        once.iterator()
        println("unexpected second iterator")
    } catch (e: IllegalStateException) {
        println("consumed")
    }
    val header = columns("Id,Tz,From,To,Sched,Hours,Rating,Comment,Event,Noise,Event").iterator()
    val fields = List(8) { header.next() }
    println(fields.joinToString("|"))
    val indices = header.asSequence().mapIndexedNotNull { index, name ->
        index.takeIf { name == "Event" }
    }.toSet()
    val data = columns("LIGHT,quiet,DEEP").iterator()
    val events = data.asSequence().filterIndexed { index, _ -> index in indices }.toList()
    println(events.joinToString("|"))
}
'''


def program(app):
    lines = (app / 'src/main/java/xyz/waozi/sleep/SleepCsv.kt').read_text().splitlines()
    return '\n'.join(['package xyz.waozi.sleep', declaration(lines, 'private fun columns('), TRACE])


def check(app):
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryFile() as output:
        directory = Path(tmp)
        source = directory / 'CsvColumns.kt'
        source.write_text(program(app))
        run_jvm(source, directory, output)
        output.seek(0)
        expected = output.read()
        if expected.count(b'malformed\n') != 2 or b'one|two\nconsumed\n' not in expected or not expected.endswith(b'LIGHT|DEEP\n'):
            raise ValueError('Unexpected Kotlin/JVM CSV trace')
        image = directory / 'columns.zx'
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image], cwd=ROOT,
                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), check=True, timeout=60)
        actual = subprocess.check_output([ROOT / 'build/ziran-run', image], cwd=ROOT, timeout=60)
        if actual != expected:
            raise ValueError(f'JVM {expected!r} ZX {actual!r}')
        print('Sleep CSV columns and event selection matched Kotlin/JVM')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    check(parser.parse_args().sleep.resolve())
