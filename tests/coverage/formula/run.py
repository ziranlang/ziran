"""Recreate the function inventory from the compiled Formula registry and cases."""
import argparse
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
FORMULA = HERE.parents[2] / 'modules/formula'


def snapshot():
    entries = [line.split('\t') for line in (HERE / 'inventory.tsv').read_text().splitlines()]
    names = [row[0] for row in entries]
    if (names != sorted(set(names)) or sum(row[1] != '-' for row in entries) != 392
            or sum(row[2] == 'yes' for row in entries) != 653):
        raise ValueError('Check the OpenFormula and Workbook inventories')
    if subprocess.check_output(['git', 'status', '--porcelain'], cwd=FORMULA):
        raise ValueError('Commit Formula changes before recording their revision')
    revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=FORMULA, text=True).strip()
    subprocess.run([sys.executable, 'tests/run.py', 'tests/cases/inventory.txt'],
                   cwd=FORMULA, check=True)
    report = subprocess.check_output([sys.executable, 'tests/coverage.py', '/dev/stdin'],
                                     input='\n'.join(names), cwd=FORMULA, text=True)
    rows = report.splitlines()[1:]
    if [line.split('\t')[0] for line in rows] != names:
        raise ValueError('Formula registry did not report every requested name')
    return revision + '\n' + '\n'.join(line.rstrip() for line in rows) + '\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    result = HERE / 'registry.tsv'
    current = snapshot()
    if parser.parse_args().check:
        if current != result.read_text():
            raise SystemExit('Stale Formula inventory')
    else:
        result.write_text(current)
