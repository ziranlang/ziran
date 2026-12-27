"""Compare real Sleep BLE decoding on Kotlin/JVM and ZX, one record at a time.

From Ziran run python3 -B tests/compiler/kotlin_sleep_ble.py ../../kryon/sleep.
The reference and ZX use exactly the same Kotlin source, including the app's
row formatter. This checks packet handling without exercising Android GATT.
"""

import argparse
from itertools import zip_longest
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declarations, run_jvm


def program(directory, case):
    # Kotlin Byte literals are signed. Walk the wire values in unsigned order.
    values = ','.join(str(i if i < 128 else i - 256) for i in range(256))
    if case == 'battery':
        return '\n'.join([
            'package xyz.waozi.sleep', *declarations(directory, case),
            'fun main() {', f'    val octets = byteArrayOf({values})',
            '    println(monitorBattery(byteArrayOf()))',
            '    println(monitorBattery(byteArrayOf(50, 0)))',
            '    for (value in octets) println(monitorBattery(byteArrayOf(value)))',
            '}', '',
        ])
    prefix = ['flag', '40', *map(str, range(1, 9))]
    calls = [f'        probe(byteArrayOf({",".join(prefix[:n])}))' for n in range(1, 11)]
    return '\n'.join([
        'package xyz.waozi.sleep', *declarations(directory, 'heart_packets'),
        'fun probe(packet: ByteArray) {',
        '    val reading = heartMeasurement(packet)',
        '    if (reading == null) println("invalid") else println(reading.row(0L, true))',
        '}', 'fun main() {', f'    val octets = byteArrayOf({values})',
        '    probe(byteArrayOf())',
        '    for (flag in octets) {', *calls, '    }',
        '    for (high in octets) {', '        for (low in octets) {',
        '            probe(byteArrayOf(1, low, high))',
        '            probe(byteArrayOf(31, low, high, 52, 18, 0, 4, -64, 3, -1, -1))',
        '        }', '    }', '}', '',
    ])


def label(index):
    if not index:
        return 'empty packet'
    if index <= 2560:
        flag, length = divmod(index - 1, 10)
        return f'flag={flag} length={length + 1}'
    pulse, layout = divmod(index - 2561, 2)
    return f'pulse={pulse} flag={31 if layout else 1}'


def compare_battery(reference, actual):
    expected = [b'null\n', b'null\n'] + [f'{n}\n'.encode() if n <= 100 else b'null\n' for n in range(256)]
    for i, (level, jvm, zx) in enumerate(zip_longest(expected, reference, actual)):
        if level != jvm or jvm != zx:
            raise ValueError(f'battery case {i}: expected {level!r}, JVM {jvm!r}, ZX {zx!r}')
    print('Matched 258 Kotlin battery cases on JVM and ZX')


def compare(reference, actual):
    count = accepted = 0
    for index, (expected, observed) in enumerate(zip_longest(reference, actual)):
        if expected != observed:
            raise ValueError(f'{label(index)}: JVM {expected!r}, ZX {observed!r}')
        count += 1
        accepted += expected != b'invalid\n'
    if count != 1 + 256 * 10 + 65536 * 2 or accepted != 648:
        raise ValueError(f'Incomplete comparison: {count} records, {accepted} accepted')
    print(f'Matched {count} Kotlin heart packets ({accepted} accepted) on JVM and ZX')


def check(directory, case):
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        source = scratch / ('Battery.kt' if case == 'battery' else 'HeartPackets.kt')
        source.write_text(program(directory, case))
        image = source.with_suffix('.zx')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                       cwd=ROOT, env=env, check=True, timeout=60)
        with tempfile.TemporaryFile() as reference, tempfile.TemporaryFile() as actual:
            run_jvm(source, scratch, reference)
            subprocess.run([ROOT / 'build/ziran-run', image], cwd=ROOT, env=env,
                           stdout=actual, check=True, timeout=120)
            reference.seek(0)
            actual.seek(0)
            if case == 'battery':
                compare_battery(reference, actual)
            else:
                compare(reference, actual)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--case', choices=['battery', 'heart_packets'])
    args = parser.parse_args()
    for case in [args.case] if args.case else ['battery', 'heart_packets']:
        check(args.sleep / 'src/main/java/xyz/waozi/sleep', case)


if __name__ == '__main__':
    main()
