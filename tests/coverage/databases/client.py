"""Build portable ZX images to check database C headers and function addresses.

Run python3 tests/coverage/databases/client.py to refresh client.json.
Use --check to repeat the builds and compare evidence, ignoring the run date.
A missing header fails the shared prerequisite for every dependent function.
Functions that cannot apply here are listed untested with the reason from inventory.py.
No database calls are executed or checked for signature or ABI compatibility.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import UTC, datetime
import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from inventory import HEADERS, NOT_APPLICABLE, headers

DATA = Path(__file__).resolve().parent
ROOT = DATA.parents[2]
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT), MAKEFLAGS='-j1')


def build(work, includes, name=None, declaration=''):
    source = work / 'client.c'
    image = work / 'client.zx'
    image.unlink(missing_ok=True)
    expression = f'&{name} == 0' if name else '0'
    lines = ''.join(f'#include <{header}>\n' for header in includes)
    source.write_text(f'{lines}{declaration}int main(void) {{ return {expression}; }}\n')
    result = subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'zx', '-o', image],
                            cwd=ROOT, env=ENV, text=True, capture_output=True, timeout=90)
    if result.returncode == 0:
        if not image.stat().st_size:
            raise RuntimeError('Empty ZX image')
        return ''
    error = result.stderr.strip().replace(str(work) + '/', '').replace(str(ROOT) + '/', '')
    if result.returncode != 1 or not error:
        raise RuntimeError(f'Compiler failed ({result.returncode}): {error or result.stdout}')
    return error


def controls(work):
    if error := build(work, ['stdlib.h'], 'abs'):
        raise RuntimeError(error)
    symbol = 'ziran_missing_database_function'
    error = build(work, ['stdlib.h'], symbol)
    if f'undeclared identifier {symbol}' not in error:
        raise RuntimeError(f'Expected undeclared identifier: {error}')
    error = build(work, ['stdlib.h'], symbol, f'extern int {symbol}(void);\n')
    if f"undefined reference to '{symbol}'" not in error:
        raise RuntimeError(f'Expected unresolved ZX reference: {error}')


def measure(work, includes, inventory, excluded):
    header = includes[0]
    names = [name for name, group in inventory['functions']]
    if not names or len(set(names)) != len(names) or any(not re.fullmatch(r'[A-Za-z_]\w*', n) for n in names):
        raise ValueError(f'Invalid function inventory for {header}')
    diagnostic = build(work, [header])
    if diagnostic and diagnostic != f'client.c:1: cannot find included file {header}':
        raise RuntimeError(diagnostic)
    if not excluded.keys() <= set(names):
        raise ValueError(f'Unknown functions in the exclusions for {header}')

    def check(name):
        if name in excluded:
            return dict(status='untested', reason=excluded[name])
        if diagnostic:
            return dict(status='fail', reason='missing-header')
        directory = work / name
        directory.mkdir()
        error = build(directory, includes, name)
        return dict(status='fail' if error else 'pass', reason=error)

    with ThreadPoolExecutor(4) as pool:
        functions = dict(zip(names, pool.map(check, names)))
    print(header, len(names), diagnostic or f"{sum(r['status'] == 'pass' for r in functions.values())} passed")
    return dict(sha256=inventory['sha256'], header=header, headers=list(includes), diagnostic=diagnostic,
                functions=functions)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    inventory = json.loads((DATA / 'inventory.json').read_bytes())
    if inventory.keys() != HEADERS.keys():
        raise ValueError('Database inventory mismatch')
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile'], cwd=ROOT, env=ENV, check=True)
    with TemporaryDirectory(prefix='ziran-client-') as directory:
        work = Path(directory).resolve()
        controls(work)
        results = {key: measure(work, headers(key), inventory[key], NOT_APPLICABLE.get(key, {}))
                   for key in HEADERS}
    artifact = DATA / 'client.json'
    if args.check:
        saved = json.loads(artifact.read_bytes())
        for record in saved.values():
            datetime.strptime(record.pop('utc'), '%Y-%m-%d')
        if saved != results:
            raise SystemExit('Database client evidence changed. Run client.py to regenerate.')
    else:
        today = datetime.now(UTC).date().isoformat()
        for record in results.values():
            record['utc'] = today
        artifact.write_text(json.dumps(results, indent=2) + '\n')


if __name__ == '__main__':
    main()
