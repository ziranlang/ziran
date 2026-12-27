"""Compare Sleep's Heart.kt row visitor and summaries on Kotlin/JVM and ZX.

Run python3 -B tests/compiler/kotlin_sleep_summary.py ../../kryon/sleep
with --jvm to check only the reference implementation.
"""

import argparse
import json
import math
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declaration, run_jvm


# Input lines, accepted offset/BPM/restart events, average BPM and RMSSD (ms).
CASES = {
    'empty': ([], [], None, None),
    'rejected': (['', 'x,60', '-1,90', '0,0', '1,301', '2,x', '6001,70'],
                 [], None, None),
    'decimal': (['+00,+060', '1,60 ', '2,2e2', '3,2147483648', '4,60,rr,+1,1024',
                 '5,60,rr,1,', '6,60,rr,1,1024,', '7,72'],
                ['0,60,false', '4,60,true', '5,60,false', '7,72,true'], 63, None),
    'legacy': (['0,1', '6000,300'], ['0,1,false', '6000,300,false'], 150.5, None),
    'short': (['0,72,start,2,960,1024'], ['0,72,true'], 72, None),
    'continuous': (['0,60,start,2,960,1024', '3000,64,rr,1,896'],
                   ['0,60,true', '3000,64,false'], 62, math.sqrt(9765.625)),
    'timeout': (['0,60,rr,2,960,1024', '3001,64,rr,1,896'],
                ['0,60,false', '3001,64,false'], 62, None),
    'restart': (['0,60,rr,2,960,1024', '1,62,start,1,896', '2,64,resume', '3,66,rr,2,960,1024'],
                ['0,60,false', '1,62,true', '2,64,true', '3,66,false'], 63, None),
    'ordering': (['1,60,rr,2,960,1024', '1,90', '0,100', '2,61,rr,1,960', '3,62'],
                 ['1,60,false', '2,61,true', '3,62,false'], 61, None),
    'partial': (['0,60,rr,2,960,1024', '1,90,rr,2,960', '2,80,rr,0', '3,70,bad,1,960',
                 '4,64,rr,1,960'], ['0,60,false', '4,64,true'], 62, None),
    'invalid_ticks': (['0,60,rr,8,960,1024,204,960,2049,960,x,1024'],
                      ['0,60,false'], 60, None),
    'limits': (['0,70,start,3,205,205,205', '1,72,start,3,2048,2048,2048'],
               ['0,70,true', '1,72,true'], 71, 0),
    'multiple_runs': (['0,70,start,3,960,1024,960', '1,72,start,3,896,1024,896'],
                      ['0,70,true', '1,72,true'], 71, math.sqrt(9765.625)),
}


def program(heart):
    lines = heart.read_text().splitlines()
    # The visitor signature spans two lines. Include its column-zero closing brace.
    start = next(i for i, line in enumerate(lines) if line.startswith('private inline fun visitHeartRows('))
    visitor = '\n'.join(lines[start:lines.index('}', start) + 1])
    body = [declaration(lines, 'package xyz.waozi.sleep'), declaration(lines, 'private class RrSummary {'),
            visitor, declaration(lines, 'internal data class HeartSummary('),
            declaration(lines, 'internal fun heartSummary('), '''
private fun probe(rows: Sequence<String>) {
    visitHeartRows(rows, 6000L) { offset, bpm, restart ->
        println("$offset,$bpm,$restart")
    }
    val summary = heartSummary(rows, 6000L)
    println(summary?.average)
    println(summary?.rmssdMs)
}

fun main() {''']
    for name, (rows, *_) in CASES.items():
        body.append(f'    println("{name}")')
        body.append(f'    probe(sequenceOf({", ".join(map(json.dumps, rows))}))')
    return '\n'.join([*body, '}', ''])


def check(output, platform, reference=None):
    lines = iter(output.splitlines())
    values = {}
    for name, (_, events, average, rmssd) in CASES.items():
        for expected in [name, *events]:
            actual = next(lines, None)
            if actual != expected:
                raise ValueError(f'{platform} {name}: expected {expected!r}, got {actual!r}')
        for field, expected in [('average', average), ('rmssdMs', rmssd)]:
            if reference is not None:
                expected = reference[name, field]
            raw = next(lines, '')
            try:
                actual = None if raw == 'null' else float(raw)
            except ValueError as exc:
                raise ValueError(f'{platform} {name} {field}: invalid {raw!r}') from exc
            if actual != expected and (actual is None or expected is None or
                                       not math.isclose(actual, expected, rel_tol=1e-12)):
                raise ValueError(f'{platform} {name} {field}: expected {expected}, got {actual}')
            values[name, field] = actual
    if next(lines, None) is not None:
        raise ValueError(f'{platform}: unexpected trailing output')
    print(f'{platform} passed {len(CASES)} Sleep heart summary cases')
    return values


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--jvm', action='store_true', help='verify JVM only')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        source = scratch / 'SleepSummary.kt'
        source.write_text(program(args.sleep / 'src/main/java/xyz/waozi/sleep/Heart.kt'))
        with tempfile.TemporaryFile() as output:
            run_jvm(source, scratch, output)
            output.seek(0)
            reference = check(output.read().decode(), 'JVM')
        if args.jvm:
            return
        image = source.with_suffix('.zx')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                       cwd=ROOT, env=env, check=True, timeout=60)
        result = subprocess.run([ROOT / 'build/ziran-run', image], cwd=ROOT, env=env,
                                stdout=subprocess.PIPE, text=True, check=True, timeout=60)
        check(result.stdout, 'ZX', reference)


if __name__ == '__main__':
    main()
