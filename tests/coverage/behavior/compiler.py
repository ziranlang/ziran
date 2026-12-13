"""Compare independent TypeScript programs, full diagnostics and declaration consumers."""

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / 'conformance'))
from corpus import SOURCES, sample


def output(*args):
    return subprocess.check_output(args, cwd=ROOT, text=True).strip()


def digest(file):
    with file.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def check(args, work):
    result = subprocess.run(args, cwd=work, env={**os.environ, 'ZIRAN_ROOT': str(ROOT),
                            'GOMAXPROCS': '2'}, timeout=20, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode < 0:
        return result.returncode, f'process terminated by signal {-result.returncode}'
    return result.returncode, result.stdout


def diagnostics(command, work, reference=False):
    try:
        code, text = check(command, work)
    except subprocess.TimeoutExpired:
        if reference:
            raise
        return ['timeout']
    if code < 0 and not reference:
        return [f'signal-{-code}']
    if code == 0:
        return []
    pattern = (r'([^/\\\s]+\.ts)\((\d+),(\d+)\): error (TS\d+):' if reference else
               r'([^/\\\s]+\.ts):(\d+):(\d+): (TS\d+):')
    items = [f'{key} {name}:{line}:{col}' for name, line, col, key in re.findall(pattern, text)]
    if not items:
        if reference:
            raise RuntimeError('Reference checker did not return a source diagnostic: ' + text[:300])
        return ['unclassified-rejection']
    return items


def row(name, expected, actual, target='Ziran checker'):
    status = 'pass' if expected == actual else 'fail'
    detail = f'Expected {expected} · observed {actual}' if status == 'fail' else f'Matched {actual}'
    return dict(id=name, status=status, detail=detail[:750], backends={target: status},
                expected=expected, observed=actual)


def run(work, limit):
    output('make', '-s', '-j1', 'build/ziran-compile')
    compiler = Path(shutil.copy2(ROOT / 'build/ziran-compile', work))
    tsc = Path(output('node', '--input-type=module', '-e',
                      "import path from './node_modules/typescript-reference/lib/getExePath.js'; console.log(path())"))
    pin = SOURCES['typescript']
    if output(tsc, '--version') != 'Version ' + pin['version']:
        raise ValueError('The TypeScript checker does not match the pinned version')
    base = output('git', 'rev-parse', 'HEAD')
    inputs = {'compiler': compiler, 'reference': tsc, 'runner': Path(__file__),
              'adapter': HERE.parent / 'conformance/corpus.py',
              'sources': HERE.parent / 'conformance/sources.json'}
    hashes = {name: digest(path) for name, path in inputs.items()}
    data = sample('typescript', 262, limit, {})
    source = work / 'case.ts'
    config = work / 'tsconfig.json'
    config.write_text(json.dumps({'files': ['case.ts'], 'compilerOptions': {
        'target': 'ESNext', 'module': 'ESNext', 'moduleResolution': 'bundler',
        'strict': True, 'types': [], 'lib': ['ESNext'], 'skipLibCheck': True, 'noEmit': True}}))
    reference = [tsc, '-p', config, '--pretty', 'false']
    ziran = [compiler, 'check', source]
    first, exact, modules = [], [], []
    for index, item in enumerate(data['cases'], 1):
        source.write_text(item['source'])
        expected = diagnostics(reference, work, True)
        observed = diagnostics(ziran, work)
        key = item['id']
        first.append(row(key, expected[0].split(' ')[0] if expected else 'accept',
                         observed[0].split(' ')[0] if observed else 'accept'))
        if expected or observed:
            exact.append(row(key, ', '.join(expected) or 'accept', ', '.join(observed) or 'accept'))
        if index % 250 == 0:
            print(f'TypeScript {index}/{len(data["cases"])}', flush=True)

    library = work / 'library.ts'
    image = work / 'library.zx'
    declaration = work / 'library.zx.d.ts'
    for name, definition, use, invalid in [
        ('generic', 'export function identity<T>(x: T): T { return x; }',
         'const n: number = api.identity(42);', 'const n: string = api.identity(42);'),
        ('interface', 'export interface RecordKey { id: number }\nexport function read(k: RecordKey): number { return k.id; }',
         'api.read({id: 1});', 'api.read({id: "1"});'),
        ('optional', 'export function greet(s?: string): string { return s ?? "hi"; }',
         'api.greet();', 'api.greet(23);'),
        ('union', 'export function choose(x: "left" | "right"): string { return x; }',
         'api.choose("left");', 'api.choose("above");')]:
        library.write_text(definition)
        declaration.unlink(missing_ok=True)
        code, _ = check([compiler, 'build', library, '-o', image], work)
        for mode, snippet in [('valid', use), ('invalid', invalid)]:
            key = name + '/' + mode
            source.write_text('import * as api from "./library";\n' + snippet)
            ref = diagnostics(reference, work, True)
            if bool(ref) != (mode == 'invalid'):
                raise ValueError('Invalid reference fixture ' + key)
            expected = ref[0].split()[0] if ref else 'accept'
            observed = diagnostics(ziran, work)
            modules.append(row('import/' + key, expected, observed[0].split()[0] if observed else 'accept'))
            if code or not declaration.is_file():
                actual = 'no emitted declaration'
            else:
                source.write_text('import * as api from "./library.zx";\n' + snippet)
                emitted = diagnostics(reference, work, True)
                actual = emitted[0].split()[0] if emitted else 'accept'
            modules.append(row('declaration/' + key, expected, actual, 'ZX declarations'))
    if hashes != {name: digest(path) for name, path in inputs.items()}:
        raise ValueError('Measured inputs changed')
    return dict(base=base, measured=datetime.now(timezone.utc).isoformat(), inputs=hashes,
                reference=pin, suites=[
        dict(name='ts-corpus', title='TypeScript upstream', results=first,
             scope=f'{len(first):,} of {data["eligible"]:,} eligible standalone files in strict ESNext mode. '
                   f'Compare acceptance or first diagnostic code against TypeScript {pin["version"]}. '
                   'This selection includes the smaller conformance sample at seed 262.'),
        dict(name='diagnostics', title='Diagnostic accuracy', results=exact,
             scope='Files rejected by either checker in the same selection. Compare the complete ordered list of diagnostic codes, files, lines and columns. Messages are excluded.'),
        dict(name='declarations', title='Imports and declarations', results=modules,
             scope='Compare valid and invalid imports with the pinned checker. Recheck consumers using declarations emitted with each ZX image.')])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--limit', type=int, help='Select the first N eligible files at seed 262')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(ROOT) or (args.limit is not None and args.limit < 1):
        parser.error('Use an external output path and a positive limit')
    with tempfile.TemporaryDirectory(prefix='ziran-types-') as tmp:
        report = run(Path(tmp), args.limit)
    for suite in report['suites']:
        print(suite['title'], sum(r['status'] == 'pass' for r in suite['results']), '/', len(suite['results']))
    args.output.write_text(json.dumps(report, indent=2) + '\n')
