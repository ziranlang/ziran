#!/usr/bin/env python3
"""Exercise the production descriptor merger without building the SDK."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    with tempfile.TemporaryDirectory(prefix='ziran-descriptor-merge-') as temporary:
        binary = Path(temporary) / 'merge'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-O1',
                        '-ffunction-sections', '-fdata-sections', '-Isrc',
                        'tests/compiler/descriptor_merge.c', 'src/compiler/semantics/types/type_records.c',
                        '-Wl,--gc-sections', '-o', str(binary)], cwd=ROOT, check=True)
        subprocess.run([str(binary)], cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
