"""Compare direct TimeUnit conversions, including Sleep's periodic backup interval."""
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_uri import compare

UNITS = ('NANOSECONDS', 'MICROSECONDS', 'MILLISECONDS', 'SECONDS', 'MINUTES', 'HOURS', 'DAYS')
METHODS = ('toNanos', 'toMicros', 'toMillis', 'toSeconds', 'toMinutes', 'toHours', 'toDays')


def main():
    with tempfile.TemporaryDirectory(prefix='kotlin-time-unit-') as directory:
        source = Path(directory) / 'Durations.kt'
        calls = [f'println(TimeUnit.{unit}.{method}(duration))'
                 for unit in UNITS for method in METHODS]
        source.write_text('''package xyz.waozi.sleep
import java.util.concurrent.TimeUnit

fun conversions(duration: Long) {
''' + '\n'.join(calls) + '''
}
fun main() {
    println(TimeUnit.DAYS.toMillis(1))
    println(java.util.concurrent.TimeUnit.MILLISECONDS.toSeconds(-1999))
    println(TimeUnit.MICROSECONDS.toMillis(9007199254740991L))
    conversions(-97L)
    conversions(0L)
    conversions(61L)
}
''')
        compare(source)
        for path, name in [('java.util.concurrent.*', 'TimeUnit'),
                           ('java.util.concurrent.TimeUnit as UnitOfTime', 'UnitOfTime')]:
            source.write_text(f'import {path}\nfun main() {{ println({name}.HOURS.toMinutes(2)) }}\n')
            check([source], expected='120\n')
        source.write_text('fun main() { println(TimeUnit.DAYS.toMillis(1)) }\n')
        check([source], diagnostic='unknown binding timeunit')


if __name__ == '__main__':
    main()
