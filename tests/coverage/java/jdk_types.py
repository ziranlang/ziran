"""Refresh the exported Java 21 class inventory and JVM lookup data."""
from pathlib import Path
import runpy
import subprocess
import sys

HERE = Path(__file__).resolve().parent
GENERATOR = HERE.parents[2] / 'src/compiler/shared/jvm/generate.py'


if __name__ == '__main__':
    rows = runpy.run_path(str(GENERATOR))['jdk_types']()
    (HERE / 'types.tsv').write_text(''.join(name + '\n' for name, _, _ in rows))
    subprocess.run([sys.executable, GENERATOR], check=True)
