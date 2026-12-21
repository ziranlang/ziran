"""Run after the canonical compiler and runner-portable build."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    with tempfile.TemporaryDirectory(prefix='accessor-signatures-') as work:
        binary = Path(work) / 'accessor-signatures'
        subprocess.run([
            os.environ.get('CC', 'cc'), '-std=gnu11', '-O1',
            '-ffunction-sections', '-fdata-sections', '-Isrc',
            'tests/compiler/accessor_signatures.c', 'src/compiler/codegen/zx01.c',
            'src/zx/context.c', 'build/libzx.a', '-Wl,--gc-sections', '-lm',
            '-o', str(binary)], cwd=ROOT, check=True)
        subprocess.run([str(binary)], cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
