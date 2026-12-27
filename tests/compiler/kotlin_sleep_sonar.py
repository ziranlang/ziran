"""Compare Sleep's unmodified SonarSignal.kt on Kotlin/JVM and ZX using synthetic PCM.

Run python3 -B tests/compiler/kotlin_sleep_sonar.py ../../kryon/sleep [--jvm-only].
No audio device or Android runtime is involved.
"""

import argparse
import math
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, run_jvm


DRIVER = '''package xyz.waozi.sleep

import kotlin.math.*

internal fun reportEcho(echo: Echo) {
    println(echo.x)
    println(echo.y)
    println(echo.guard)
    println(echo.magnitude)
}

fun main() {
    val probe = SonarSignal.probe()
    println(probe.size)
    for (sample in probe) println(sample)
    reportEcho(SonarSignal.measure(ShortArray(sonarFrame)))
    val carrier = SonarSignal.measure(ShortArray(sonarFrame) { probe[it] })
    reportEcho(carrier)
    val cosine = SonarSignal.measure(ShortArray(sonarFrame) {
        (480 * cos(2 * PI * sonarFrequency * it / sonarRate)).roundToInt().toShort()
    })
    reportEcho(cosine)
    println(carrier.rotationFrom(cosine))
    println(cosine.rotationFrom(carrier))
    for (frequency in listOf(20750, 21250)) {
        reportEcho(SonarSignal.measure(ShortArray(sonarFrame) {
            (480 * sin(2 * PI * frequency * it / sonarRate)).roundToInt().toShort()
        }))
    }
    for (size in listOf(0, sonarFrame - 1, sonarFrame + 1)) {
        try {
            SonarSignal.measure(ShortArray(size))
        } catch (error: IllegalArgumentException) {
            println(size)
        }
    }
    calibrationCases()
}
'''


def expected_lines():
    yield 'probe length', '4800'
    for i in range(4800):
        yield f'probe[{i}]', str(round(480 * math.sin(2 * math.pi * 21000 * i / 48000)))
    for label, values in [('silence', (0., 0., 0., 0.)), ('sine', (0., 480., 0., 480.)),
                          ('cosine', (480., 0., 0., 480.))]:
        for field, value in zip(('x', 'y', 'guard', 'magnitude'), values):
            yield f'{label}.{field}', value
    yield 'forward rotation', math.pi / 2
    yield 'reverse rotation', -math.pi / 2
    for frequency in (20750, 21250):
        for field, value in zip(('x', 'y', 'guard', 'magnitude'), (0., 0., 480., 0.)):
            yield f'{frequency}.{field}', value
    for size in (0, 959, 961):
        yield 'rejected frame', str(size)
    for index, value in enumerate(('0', '2208', '4167', 'null', 'null', '0')):
        yield f'movement[{index}]', value
    yield 'lost', 'Sonar signal lost. Check the speaker and microphone before restarting.'
    yield 'weak', 'No clear 21 kHz signal. Check media volume and uncover the speaker and microphone.'
    yield 'unstable', 'Unstable sonar signal. Keep the phone still and try again in a quiet room.'


def verify(stream, reference=None):
    stream.seek(0)
    engine = 'JVM' if reference is None else 'ZX'
    values = []
    for index, (label, nominal) in enumerate(expected_lines()):
        line = stream.readline().decode().rstrip('\r\n')
        expected = nominal if reference is None else reference[index]
        if isinstance(nominal, float):
            # Allow PCM quantization against ideal tones, but compare engines tightly.
            tolerance = 0.5 if reference is None and 'rotation' not in label else 1e-7
            value = float(line)
            matches = math.isclose(value, expected, rel_tol=0, abs_tol=tolerance)
        else:
            value = line
            matches = value == expected
        if not matches:
            raise ValueError(f'{label}: expected {expected!r}, {engine} got {value!r}')
        values.append(value)
    if stream.read(1):
        raise ValueError(f'Unexpected extra {engine} output')
    return values


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--jvm-only', action='store_true')
    args = parser.parse_args()
    signal = args.sleep.resolve() / 'src/main/java/xyz/waozi/sleep/SonarSignal.kt'
    calibration = Path(__file__).resolve().with_name('kotlin_sleep_sonar_calibration.kt')
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        source = directory / 'Sonar.kt'
        source.write_text(DRIVER)
        with tempfile.TemporaryFile() as output:
            run_jvm(source, directory, output, signal, calibration)
            reference = verify(output)
        print(f'Kotlin/JVM verified {len(reference)} sonar outputs', flush=True)
        if args.jvm_only:
            return
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        image = source.with_suffix('.zx')
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, signal, calibration, '-o', image],
                       cwd=ROOT, env=env, check=True, timeout=60)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], cwd=ROOT, check=True, timeout=30)
        with tempfile.TemporaryFile() as output:
            subprocess.run([ROOT / 'build/ziran-run', image], cwd=ROOT, env=env,
                           stdout=output, check=True, timeout=60)
            verify(output, reference)
        print(f'ZX matched all {len(reference)} Kotlin/JVM sonar outputs')


if __name__ == '__main__':
    main()
