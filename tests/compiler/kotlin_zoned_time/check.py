"""Compare Sleep's production declarations with Kotlin/JVM across host TZ changes.

Run python3 -B tests/compiler/kotlin_zoned_time/check.py ../../kryon/sleep
from the SDK root. Use --jvm for a reference-only run.
"""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from kotlin_sleep import ROOT, declaration, run_jvm


# Negative fractional seconds, leap day, New York spring gap and fall fold,
# Lord Howe's half-hour transition and Kathmandu's local midnight.
STAMPS = (-1, 0, 951782400123, 1710053999999, 1710054000000,
          1730613599999, 1730613600000, 1712415599999, 1712415600000,
          1704046499999, 1704046500000)
ZONES = ('America/New_York', 'Australia/Lord_Howe', 'Asia/Kathmandu', 'Etc/UTC', 'Pacific/Apia')


# Each call runs in every zone. Include the two sides of the first occurrence
# in a fold, a weekly repeat, a skipped Friday in Apia, and Wake's overrides.
ALARMS = (
    'Wake(1, 150).next(1710046800000L)',  # New York spring 02:30
    'Wake(2, 90).next(1730611799999L)',  # New York fall 01:30
    'Wake(3, 90).next(1730611800000L)',
    'Wake(4, 105).next(1712412000000L)',  # Lord Howe fall 01:45
    'Wake(5, 135).next(1728135000000L)',  # Lord Howe spring 02:15
    'Wake(6, 480, days = 16).next(1325152800000L)',  # Apia, Dec 29 2011
    'Wake(7, 90, days = 64).next(1730611800000L)',
    'Wake(8, 480, days = 1, skipUntil = 1710162000000L).next(1710046800000L)',
    'Wake(9, 0).next(-1L, ZoneId.systemDefault())',
    'Wake(10, 480, fixedAt = 1234567890123L).next(0L)',
    'Wake(11, 480, snooze = 1710046800001L).next(1710046800000L)',
    'Wake(12, 90).accepts(1730611800000L, 1730615400000L)',
    'Wake(13, 90).accepts(1730615400000L, 1730615400000L)',
)


def fixture(sleep):
    model = sleep / 'src/main/java/xyz/waozi/sleep/Model.kt'
    text = model.read_text()
    lines = text.splitlines()
    start = text.index('data class Wake(')
    # Keep the complete production class, stripping only Room annotations.
    wake = text[start:text.index('\n}', start) + 2]
    wake = re.sub(r'@PrimaryKey |@ColumnInfo\([^)]*\) ', '', wake)
    anchors = ('package ', 'import java.time.*', 'import java.time.format.DateTimeFormatter',
               'val timeFormat:', 'fun clock(', 'fun day(', 'fun now(')
    return '\n'.join([*(declaration(lines, name) for name in anchors), wake, '''
fun probe(ms: Long) {
    println(day(ms).toString())
    println(clock(ms).toString())
    println(clock(ms).format(timeFormat))
    println(timeFormat.format(clock(ms)))
}
fun main() {
    println(now())
    println(LocalTime.of(3, 4).format(timeFormat))''',
        *(f'    probe({stamp}L)' for stamp in STAMPS),
        *(f'    println({call})' for call in ALARMS), '}', ''])


def checked(output, start):
    stamp, *rows = output.splitlines()
    if not start <= int(stamp) <= time.time_ns() // 1000000:
        raise AssertionError(f'currentTimeMillis outside process interval: {stamp}')
    if len(rows) != 1 + len(STAMPS) * 4 + len(ALARMS) or rows[0] != '03:04':
        raise AssertionError(rows)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--jvm', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        scratch = Path(directory)
        source = scratch / 'Zoned.kt'
        image = source.with_suffix('.zx')
        source.write_text(fixture(args.sleep))
        os.environ['ZIRAN_ROOT'] = str(ROOT)
        os.environ['TZ'] = ZONES[0]
        start = time.time_ns() // 1000000
        with tempfile.TemporaryFile(mode='w+') as output:
            run_jvm(source, scratch, output)
            output.seek(0)
            reference = checked(output.read(), start)
        if not args.jvm:
            subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                           cwd=ROOT, check=True, timeout=90)
        cache = Path(os.environ.get('GRADLE_USER_HOME', Path.home() / '.gradle'))
        base = cache / 'caches/modules-2/files-2.1/org.jetbrains.kotlin/kotlin-stdlib/2.3.20'
        stdlib, = base.glob('*/kotlin-stdlib-2.3.20.jar')
        for zone in ZONES:
            os.environ['TZ'] = zone
            if zone != ZONES[0]:
                start = time.time_ns() // 1000000
                reference = checked(subprocess.check_output([
                    'java', '-XX:ActiveProcessorCount=1', '-Xmx128m', '-cp',
                    os.pathsep.join([directory, str(stdlib)]), 'xyz.waozi.sleep.ZonedKt'
                ], text=True, timeout=30), start)
            if not args.jvm:
                start = time.time_ns() // 1000000
                result = checked(subprocess.check_output([ROOT / 'build/ziran-run', image],
                                 cwd=ROOT, text=True, timeout=30), start)
                for i, (actual, expected) in enumerate(zip(result, reference)):
                    if actual != expected:
                        alarm = i - 1 - len(STAMPS) * 4
                        case = ALARMS[alarm] if alarm >= 0 else STAMPS[(i - 1) // 4]
                        raise AssertionError((zone, case, actual, expected))
            print('JVM' if args.jvm else 'JVM = ZX', zone, len(STAMPS), 'instants',
                  len(ALARMS), 'alarm checks')


if __name__ == '__main__':
    main()
