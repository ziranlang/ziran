"""Require the image executors to reject the same calls as ndk_file_reference."""

from pathlib import Path
import tempfile

import ndk_behavior as behavior
import ndk_checked_failures as checked
from ndk_children import observe
import ndk_fdsan_cases
import ndk_file_reference as reference
import ndk_files


def main():
    calls = [*reference.invalid_calls(), *ndk_fdsan_cases.violations()]
    with tempfile.TemporaryDirectory(prefix='ndk-file-failures-') as scratch:
        root = Path(scratch)
        work = root / 'work'
        work.mkdir()
        source, image, binary = (root / ('calls' + suffix) for suffix in ('.c', '.zx', ''))
        source.write_text(checked.program(calls, declarations=(*ndk_files.SUITES, ndk_fdsan_cases)))
        behavior.command(behavior.COMPILER, 'source', source, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
        for label, command in [('zx', [behavior.RUNNER, image]), ('native', [binary])]:
            checked.verify(label, command, work, calls)
            if any(work.iterdir()):
                raise ValueError(f'{label} left files behind after rejected calls')


if __name__ == '__main__':
    observe(main)
