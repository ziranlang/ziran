"""Compare the SDK URI implementation with Kotlin/JVM on unchanged .kt files."""

import argparse
from pathlib import Path
import tempfile

from kotlin_package import CASES, check
from kotlin_sleep import run_jvm


def compare(main, *dependencies):
    with tempfile.TemporaryDirectory(prefix='kotlin-uri-') as directory:
        scratch = Path(directory)
        reference = scratch / 'jvm.txt'
        with reference.open('wb') as out:
            run_jvm(main, scratch, out, *dependencies)
        expected = reference.read_text()
        print(f'{main.name} JVM returned {len(expected.splitlines())} values')
        check([main, *dependencies], expected=expected)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path, nargs='?')
    args = parser.parse_args()
    compare(CASES / 'Uri.kt')
    if args.sleep:
        compare(CASES / 'sleep/Radio.kt',
                args.sleep.resolve() / 'src/main/java/xyz/waozi/sleep/NatureMix.kt')
