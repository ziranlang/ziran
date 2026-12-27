"""Compare single-threaded Sleep listener control flow and lock ownership on JVM and ZX."""

import argparse
from pathlib import Path
import tempfile

from kotlin_package import check
from kotlin_sleep import run_jvm


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--jvm-only', action='store_true')
    args = parser.parse_args()
    source = Path(__file__).with_name('SleepMonitor.kt').resolve()
    with tempfile.TemporaryDirectory() as directory:
        scratch = Path(directory)
        output = scratch / 'monitor.txt'
        with output.open('wb') as stream:
            run_jvm(source, scratch, stream)
        expected = output.read_text()
        if expected != 'true\ntrue\ncleanup\ntrue\nempty\ntrue\n72\nfalse\ntrue\ninvalid\nfalse\ntrue\n':
            raise ValueError(f'Unexpected Kotlin monitor lifecycle {expected!r}')
        print('PASS JVM monitor ownership, stale events, early return and exception cleanup')
        if not args.jvm_only:
            check([source], expected=expected)


if __name__ == '__main__':
    main()
