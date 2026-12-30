"""Run python3 -B tests/compiler/kotlin_package.py [../../kryon/sleep] after building the SDK."""

import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = ROOT / 'tests/compiler/kotlin_package'
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))


def check(sources, *, expected=None, diagnostic=None):
    orders = (sources, sources[::-1]) if len(sources) > 1 else (sources,)
    for order in orders:
        label = ', '.join(path.name for path in order)
        with tempfile.TemporaryDirectory(prefix='kotlin-package-') as directory:
            image = Path(directory) / 'output.zx'
            result = subprocess.run(
                [ROOT / 'build/ziran-compile', 'source', *order, '-o', image],
                cwd=ROOT, env=ENV, capture_output=True, text=True, timeout=120)
            messages = (result.stdout + result.stderr).replace(str(CASES), '')
            if diagnostic:
                if result.returncode <= 0 or diagnostic not in messages.lower():
                    raise SystemExit(f'{label}: expected rejection mentioning {diagnostic!r}, '
                                     f'got exit {result.returncode}\n{messages}')
                continue
            if result.returncode:
                raise SystemExit(f'{label}: compilation failed ({result.returncode})\n{messages}')
            run = subprocess.run([ROOT / 'build/ziran-run', image], cwd=ROOT, env=ENV,
                                 stdout=subprocess.PIPE, text=True, check=True, timeout=60)
            if run.stdout != expected:
                raise SystemExit(f'{label}: expected {expected!r}, got {run.stdout!r}')
    print(f'PASS {label}' + (' in both orders' if len(sources) > 1 else ''))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', nargs='?', type=Path)
    args = parser.parse_args()
    sources = [CASES / 'Main.kt', CASES / 'Other.kt']
    check(sources, expected='14\n28\n31\n20\n')
    check([CASES / "First.kt", CASES / "Second.kt", CASES / "Parent.kt"],
          expected="true\nfalse\ntrue\n16\n")
    check([CASES / 'Usage.kt', CASES / 'Values.kt', CASES / 'Other.kt'],
          expected='21\n45\n42\n5\n1\n1\n-1\n0\n0\n-3\n-3\n')
    check([*sources, sources[0]], diagnostic='duplicate kotlin source')
    check([*sources, CASES / 'Foreign.kt'], diagnostic='package')
    check([CASES / 'Private.kt', CASES / 'Other.kt'], diagnostic='offset')
    if args.sleep:
        package = args.sleep.resolve() / 'src/main/java/xyz/waozi/sleep'
        check([CASES / 'sleep/Main.kt', package / 'SettingSection.kt', package / 'NatureMix.kt'],
              expected='true\nCoast\ntrue\nfalse\n22050\n6\n0/Drizzle/true|1/Coast/true|2/Storm/true\nHEART, HUE, EVENTS, HEALTH, AUTO, LUCID, FILES, BACKUPS, GOAL, BEDTIME\n')


if __name__ == '__main__':
    main()
