"""Run Sleep's shake counter through an anonymous callback on Kotlin/JVM and ZX."""

import argparse
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_sleep import declaration, run_jvm


# Include both arm thresholds, both sides of the 300 ms debounce and a
# sustained high acceleration that must not count twice without rearming.
SAMPLES = [(0, 19), (0, 7), (0, 18), (1, 13), (299, 18), (300, 20), (301, 20),
           (310, 6), (600, 19), (601, 14), (602, 19), (603, 9), (604, 17), (605, 18)]


def fixture(sleep):
    sensor = sleep / 'src/main/java/xyz/waozi/sleep/SensorChallenge.kt'
    counter = declaration(sensor.read_text().splitlines(), 'internal class ShakeCounter {')
    calls = '\n'.join(f'    listener.onSample({ms}L, {g}f)' for ms, g in SAMPLES)
    return f'''package xyz.waozi.sleep

{counter}

interface SampleListener {{ fun onSample(ms: Long, magnitude: Float) }}
fun main() {{
    val counter = ShakeCounter()
    val listener = object : SampleListener {{
        override fun onSample(ms: Long, magnitude: Float) {{
            counter.sample(ms, magnitude)
            println(counter.count)
        }}
    }}
{calls}
}}
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    parser.add_argument('--jvm-only', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        scratch = Path(directory)
        source = scratch / 'Shake.kt'
        source.write_text(fixture(args.sleep))
        output = scratch / 'reference.txt'
        with output.open('wb') as stream:
            run_jvm(source, scratch, stream)
        expected = output.read_text()
        if expected.split() != '0 0 1 1 1 2 2 2 2 2 2 2 2 3'.split():
            raise ValueError(f'Unexpected ShakeCounter sequence {expected!r}')
        print(f'PASS Kotlin/JVM processed {len(SAMPLES)} shake samples')
        if not args.jvm_only:
            check([source], expected=expected)


if __name__ == '__main__':
    main()
