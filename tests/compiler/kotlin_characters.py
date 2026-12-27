"""Compare character classification and decimal conversion for every Kotlin Char on JVM and ZX.

Run with python3 -B tests/compiler/kotlin_characters.py after building Ziran.
Use the same JDK and Kotlin compiler as the Sleep reference checks.
"""

import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, run_jvm


def program():
    # Split literals below the class file's modified UTF-8 constant limit. Keep
    # surrogate code units in separate chunks to exercise each as a Kotlin Char.
    yield 'package xyz.waozi.sleep'
    yield 'fun dump(text: String) {'
    yield '    var i = 0'
    yield '    while (i < text.length) {'
    yield '        println(text.substring(i, i + 1).count(Char::isLetterOrDigit))'
    yield '        val digit = text[i].digitToIntOrNull()'
    yield '        println(digit ?: -1)'
    yield '        i++'
    yield '    }'
    yield '}'
    yield 'fun main() {'
    for start in range(0, 65536, 1024):
        chars = ''.join(f'\\u{unit:04x}' for unit in range(start, start + 1024))
        yield f'    dump("{chars}")'
    yield '}'


def compare(expected, actual):
    digit_results = {f'{number}\n'.encode() for number in range(-1, 10)}
    accepted = digits = 0
    for unit in range(65536):
        ref, value = expected.readline(), actual.readline()
        if ref not in (b'0\n', b'1\n') or ref != value:
            raise ValueError(f'Char U+{unit:04X} Kotlin/JVM {ref!r}, ZX {value!r}')
        accepted += ref == b'1\n'
        ref, value = expected.readline(), actual.readline()
        if ref not in digit_results or ref != value:
            raise ValueError(f'Digit U+{unit:04X} Kotlin/JVM {ref!r}, ZX {value!r}')
        digits += ref != b'-1\n'
    if expected.read(1) or actual.read(1):
        raise ValueError('Extra character results')
    print(f'All 65536 Char values matched, {accepted} letters or digits, {digits} decimal digits')


def main():
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        source = directory / 'Characters.kt'
        source.write_text('\n'.join(program()) + '\n')
        image = source.with_suffix('.zx')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                       env=env, cwd=ROOT, check=True, timeout=60)
        with tempfile.TemporaryFile() as expected, tempfile.TemporaryFile() as actual:
            run_jvm(source, directory, expected)
            subprocess.run([ROOT / 'build/ziran-run', image], cwd=ROOT, env=env,
                           stdout=actual, check=True, timeout=60)
            expected.seek(0)
            actual.seek(0)
            compare(expected, actual)


if __name__ == '__main__':
    main()
