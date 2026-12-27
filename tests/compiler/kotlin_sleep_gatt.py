"""Compare Sleep's GATT state machine on Kotlin/JVM and ZX without a radio.

Run python3 -B tests/compiler/kotlin_sleep_gatt.py ../../kryon/sleep in the SDK.
Only the file-writing overload is excluded. The real row sink, measurement
parser, battery decoder and connection state machine run on both targets.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declaration, declarations, run_jvm


TRACE = '''
class Token(val id: Int)

fun main() {
    val heart = Token(1)
    val old = Token(1)
    val descriptor = Token(2)
    val stale = Token(2)
    val battery = Token(3)
    val packet = byteArrayOf(16, 60, 0, 4)
    val level = byteArrayOf(75)
    for (mask in 0..511) {
        val stream = HeartStream()
        val gatt = HeartGatt<Token, Token>(stream)
        var calls = 0
        val connected = gatt.connected { calls++; mask and 1 != 0 }
        val again = gatt.connected { calls++; true }
        val discovered = gatt.discovered(heart, descriptor) { c, d ->
            calls++
            c === heart && d === descriptor && mask and 2 != 0
        }
        val early = gatt.changed(heart, packet)?.bpm
        val wrong = gatt.written(stale, true) { calls++; battery }
        val written = gatt.written(descriptor, mask and 4 != 0) { calls++; battery }
        val duplicate = gatt.written(descriptor, true) { calls++; battery }
        if (mask and 8 != 0) gatt.disconnected()
        val unrelated = gatt.battery(old, true, level)
        val power = gatt.battery(battery, mask and 16 != 0, level)
        val repeated = gatt.battery(battery, true, level)
        val first = gatt.changed(heart, packet)
        var row = ""
        if (first != null) stream.record(1L, first, false) { row = it }
        if (mask and 32 != 0) gatt.changed(heart, byteArrayOf(4, 60)) { calls++ }
        if (mask and 64 != 0) {
            gatt.disconnected()
            gatt.connected { true }
            gatt.discovered(old, stale) { _, _ -> true }
            gatt.written(stale, true) { null }
        }
        val second = gatt.changed(if (mask and 128 != 0) old else heart,
                                  if (mask and 256 != 0) null else packet)
        if (second != null) stream.record(2L, second, false) { row = it }
        println("$mask/$connected/$again/$discovered/$early/$wrong/$written/$duplicate/$unrelated/$power/$repeated/$calls/$row")
    }
}
'''


def program(app):
    directory = app / 'src/main/java/xyz/waozi/sleep'
    lines = (directory / 'Heart.kt').read_text().splitlines()
    stream = declaration(lines, 'internal class HeartStream {')
    start = stream.index('    fun record(elapsed: Long, reading: HeartMeasurement, file: File)')
    end = stream.index('    fun record(elapsed: Long, reading: HeartMeasurement, resumed:')
    return '\n'.join(['package xyz.waozi.sleep', *declarations(directory, 'battery'),
                      *declarations(directory, 'heart_packets'), stream[:start] + stream[end:],
                      declaration(lines, 'internal class HeartGatt<'), TRACE])


def check(app):
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        source = directory / 'MonitorSession.kt'
        source.write_text(program(app))
        with tempfile.TemporaryFile() as output:
            run_jvm(source, directory, output)
            output.seek(0)
            expected = output.read().splitlines()
        if len(expected) != 512 or not expected[23].endswith(b'/2,60,rr,1,1024'):
            raise ValueError('Unexpected JVM results')
        image = directory / 'MonitorSession.zx'
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image], cwd=ROOT,
                       env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), check=True, timeout=60)
        actual = subprocess.check_output([ROOT / 'build/ziran-run', image], cwd=ROOT, timeout=60).splitlines()
        for jvm, zx in zip(expected, actual, strict=True):
            if jvm != zx:
                raise ValueError(f'JVM {jvm!r} ZX {zx!r}')
        print('Matched 512 Kotlin/JVM GATT callback sequences on ZX')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    check(parser.parse_args().sleep.resolve())
