"""Check the shared JVM data, including the Android java.* profile."""
import argparse
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[4]


def generate(write=False):
    subprocess.run([sys.executable, ROOT / 'src/compiler/shared/jvm/generate.py',
                    *([] if write else ['--check'])], check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--write', action='store_true')
    generate(parser.parse_args().write)
