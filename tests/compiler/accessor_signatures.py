"""Run after the canonical compiler and runner-portable build."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# FTLC needs the portable runtime sources instead of the system compiler's archive.
PORTABLE = [path for path in (ROOT / 'zx-runtime/portable.mk').read_text().split()
            if path.endswith('.c')]


def main():
    with tempfile.TemporaryDirectory(prefix='accessor-signatures-') as work:
        binary = Path(work) / 'accessor-signatures'
        subprocess.run([
            ROOT / 'tests/standalone-cc', '-std=gnu11', '-O1',
            '-ffunction-sections', '-fdata-sections', '-Isrc',
            'tests/compiler/accessor_signatures.c', 'src/compiler/codegen/zx01.c',
            'src/zx/context.c', '-DZX_PORTABLE', *PORTABLE, '-Wl,--gc-sections', '-lm',
            '-o', str(binary)], cwd=ROOT, check=True)
        subprocess.run([str(binary)], cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
