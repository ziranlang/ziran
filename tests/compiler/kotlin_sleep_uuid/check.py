"""Run python3 -B tests/compiler/kotlin_sleep_uuid/check.py ../../kryon/sleep with a built SDK."""

import argparse
from pathlib import Path
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from kotlin_sleep import declaration
from kotlin_uri import compare


ANCHORS = (
    'package xyz.waozi.sleep',
    'import java.util.UUID',
    'private fun heartUuid(',
    'internal val heartService =',
    'private val measurement =',
    'private val batteryService =',
    'private val batteryLevel =',
    'private val notifications =',
)

TRACE = '''
private fun parse(text: String) {
    try {
        println(UUID.fromString(text).toString())
    } catch (error: IllegalArgumentException) {
        println("rejected")
    }
}

fun main() {
    val first = java.util.UUID.randomUUID()
    val second = UUID.randomUUID()
    val text = first.toString()
    check(text.length == 36 && text[14] == '4')
    check(text[19] == '8' || text[19] == '9' || text[19] == 'a' || text[19] == 'b')
    check(first != second && first == java.util.UUID.fromString(text))
    println(heartService.toString())
    println(measurement.toString())
    println(batteryService.toString())
    println(batteryLevel.toString())
    println(notifications.toString())
    val upper = UUID.fromString("0000180D-0000-1000-8000-00805F9B34FB")
    println(upper.toString())
    println(upper == heartService)
    println(heartService == batteryService)
    println(measurement != batteryLevel)
    println(UUID.fromString(notifications.toString()) == notifications)
    parse("180d-0-1000-8000-805f9b34fb")
    parse("180d-zz-1000-8000-805f9b34fb")
    parse("0000180d-0000-1000-8000-00805f9b34fg")
    parse("0000180d-0000-1000-8000")
    parse("0000180d-0000-1000-8000-00805f9b34fb0")
    parse("")
}
'''


def check(sleep):
    heart = sleep / 'src/main/java/xyz/waozi/sleep/Heart.kt'
    lines = heart.read_text().splitlines()
    body = [declaration(lines, anchor) for anchor in ANCHORS]
    with tempfile.TemporaryDirectory(prefix='kotlin-sleep-uuid-') as directory:
        source = Path(directory) / 'Heart.kt'
        source.write_text('\n'.join([*body, TRACE]))
        compare(source)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    check(parser.parse_args().sleep.resolve())
