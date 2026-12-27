"""Compare Sleep's stereo mixer sample by sample against Kotlin/JVM.

Run python3 -B tests/compiler/kotlin_sleep_audio.py ../kryon/sleep. This
exercises generated PCM, including phase across buffer changes, without
opening a sound device or requiring an Android runtime.
"""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from kotlin_sleep import ROOT, declaration, run_jvm


DRIVER = '''
fun main() {
    val mixer = StereoTones()
    for (difference in listOf(0, 2, 4, 8, 0)) {
        val mono = ShortArray(mixRate)
        val stereo = ShortArray(mixRate * 2)
        mixer.mix(mono, stereo, difference, 1f)
        for (sample in stereo) println(sample)
    }
    for (size in listOf(0, 1, 127, 512, 33)) {
        val input = ShortArray(size) { i -> if (i % 2 == 0) 32767 else -32768 }
        val stereo = ShortArray(size * 2)
        mixer.mix(input, stereo, 12, .5f)
        for (sample in stereo) println(sample)
    }
    for (invalid in listOf(-1, 13)) {
        try {
            mixer.mix(ShortArray(1), ShortArray(2), invalid, 1f)
        } catch (error: IllegalArgumentException) { println("frequency") }
    }
    try {
        mixer.mix(ShortArray(1), ShortArray(1), 2, 1f)
    } catch (error: IllegalArgumentException) { println("channels") }
}
'''


def program(sleep):
    lines = (sleep / 'src/main/java/xyz/waozi/sleep/NatureMix.kt').read_text().splitlines()
    return '\n'.join(['package xyz.waozi.sleep', 'import kotlin.math.PI', 'import kotlin.math.sin',
                      declaration(lines, 'internal const val mixRate ='),
                      declaration(lines, 'internal class StereoTones {'), DRIVER])


def check(reference, actual):
    count = 0
    for difference in (0, 2, 4, 8, 0):
        previous = [0, 0]
        crossings = [0, 0]
        for frame in range(22050):
            for channel in (0, 1):
                expected = int(reference.readline())
                value = int(actual.readline())
                if value != expected:
                    raise ValueError(f'Sample {count}: JVM {expected}, ZX {value}')
                if frame and previous[channel] <= 0 < value:
                    crossings[channel] += 1
                if not difference and frame >= 22050 - 1024 and value:
                    raise ValueError('Oscillator did not fade to silence')
                previous[channel] = value
                count += 1
        if difference and crossings != [180, 180 + difference]:
            raise ValueError(f'Incorrect positive crossings for {difference} Hz: {crossings}')
    clipped = set()
    for _ in range(2 * (1 + 127 + 512 + 33)):
        expected, value = int(reference.readline()), int(actual.readline())
        if expected != value or not -32768 <= value <= 32767:
            raise ValueError(f'Sample {count}: JVM {expected}, ZX {value}')
        if value in (-32768, 32767):
            clipped.add(value)
        count += 1
    if len(clipped) != 2:
        raise ValueError('Missing clipping boundary')
    for stream in (reference, actual):
        if stream.read(64) != b'frequency\nfrequency\nchannels\n':
            raise ValueError('Unexpected invalid argument handling or extra samples')
    print(f'Matched {count} PCM samples and 3 invalid mixer calls on Kotlin/JVM and ZX')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        source = directory / 'Stereo.kt'
        source.write_text(program(args.sleep))
        image = source.with_suffix('.zx')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                       env=env, cwd=ROOT, check=True, timeout=60)
        with tempfile.TemporaryFile() as reference, tempfile.TemporaryFile() as actual:
            run_jvm(source, directory, reference)
            subprocess.run([ROOT / 'build/ziran-run', image], cwd=ROOT, env=env,
                           stdout=actual, check=True, timeout=120)
            reference.seek(0)
            actual.seek(0)
            check(reference, actual)


if __name__ == '__main__':
    main()
