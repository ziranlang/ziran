"""Measure paths outside the strict Test262 SameValue inventory."""

import argparse
from collections import Counter
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tarfile
import tempfile

from compiler import check, digest, HERE, output, ROOT, SOURCES
from corpus import fetch

PIN = SOURCES['test262']
SEED = 941

# Duplicate declarations, yield in a generator parameter initializer, and
# invalid numeric separators have syntax diagnostics outside TS1xxx.
EARLY_ERRORS = ('TS2300', 'TS2451', 'TS2523', 'TS6188', 'TS6189')


def select(limit):
    url = f"https://codeload.github.com/{PIN['repo']}/tar.gz/{PIN['revision']}"
    profiles = {'parse': [], 'throws': [], 'async': []}
    with tarfile.open(fetch(url, PIN['archive']), 'r|gz') as archive:
        for entry in archive:
            name = entry.name.partition('/')[2]
            if (not entry.isfile() or not name.startswith(('test/language/', 'test/built-ins/'))
                    or not name.endswith('.js') or entry.size > 16384 or name.endswith('_FIXTURE.js')):
                continue
            try:
                text = archive.extractfile(entry).read().decode('utf-8-sig')
            except UnicodeDecodeError:
                continue
            meta = re.search(r'/\*---(.*?)---\*/', text, re.S)
            if not meta or re.search(r'^includes:', meta[1], re.M):
                continue
            flags = re.search(r'^flags:\s*\[([^\]]*)\]', meta[1], re.M)
            mode = flags[1].strip() if flags else ''
            if mode not in ('', 'onlyStrict', 'async', 'module'):
                continue
            body = text[meta.end():]
            if 'negative:' in meta[1]:
                if 'phase: parse' not in meta[1] or 'type: SyntaxError' not in meta[1] or mode == 'async':
                    continue
                # Parse only. No negative fixture is ever executed.
                if mode == 'onlyStrict':
                    body = '"use strict";\n' + body
                profiles['parse'].append((name, body, mode))
                continue
            if (mode == 'module' or re.search(r'\$(?!DONE\b)[A-Za-z]|\b(?:eval|globalThis|Test262Error)\b', body)
                    or re.search(r'\bassert\b(?!\.(?:sameValue|throws)\s*\()', body)):
                continue
            if mode == 'async' and '$DONE' in body and 'assert.sameValue' in body:
                profiles['async'].append((name, body, mode))
            elif mode != 'async' and 'assert.throws' in body and '$DONE' not in body:
                profiles['throws'].append((name, body, mode))
    for name, entries in profiles.items():
        entries.sort(key=lambda item: hashlib.sha256(f'{SEED}:{item[0]}'.encode()).digest())
        yield name, len(entries), entries[:limit]


HARNESS = '''
let __checks = 0;
const assert = {
  sameValue(a,b) {
    if (!Object.is(a,b)) throw new Error('SameValue mismatch');
    __checks++;
  },
  throws(type,fn) {
    try { fn(); } catch (e) {
      if (e === null || e === undefined || e.constructor !== type) throw new Error('Different exception');
      __checks++;
      return;
    }
    throw new Error('Missing exception');
  }
};
function $DONE(error) {
  if (error !== undefined) throw error;
  print(__checks);
}
'''


def prepare_fixtures(work, profiles):
    """Keep selected tests' relative imports beside the pinned fixture files."""
    directories = {str(Path(key).parent) + '/' for _, _, entries in profiles
                   for key, _, _ in entries}
    url = f"https://codeload.github.com/{PIN['repo']}/tar.gz/{PIN['revision']}"
    with tarfile.open(fetch(url, PIN['archive']), 'r|gz') as archive:
        for entry in archive:
            name = entry.name.partition('/')[2]
            path = Path(name)
            if (not entry.isfile() or '_FIXTURE' not in path.name
                    or not any(name.startswith(directory) for directory in directories)):
                continue
            if path.is_absolute() or '..' in path.parts:
                raise ValueError('Invalid Test262 fixture path')
            target = work / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(archive.extractfile(entry).read())
    # Test262 fixture .js files use ECMAScript module syntax.
    (work / 'package.json').write_text('{"type":"module"}\n')


MODULES = {
    'live-binding': ('export let n=1; export function add(){n+=2;}',
                     'import {n,add} from "./lib.mjs";', 'add(); print(n);'),
    'default-export': ('export default function f(n){return n*n;}',
                       'import square from "./lib.mjs";', 'print(square(7));'),
    'namespace': ('export const x=3; export const y=4;',
                  'import * as v from "./lib.mjs";', 'print(v.x+v.y);'),
    'import-alias': ('export const name="north";',
                     'import {name as side} from "./lib.mjs";', 'print(side);'),
    're-export': ('export {value as renamed} from "./inner.mjs";',
                  'import {renamed} from "./lib.mjs";', 'print(renamed);'),
    'shared-instance': ('export const values=[];',
                        'import {values as a} from "./lib.mjs"; import {values as b} from "./lib.mjs";',
                        'a.push(4); print(b.length);'),
}


def run(work, limit, iterations):
    base = output('git', 'rev-parse', 'HEAD')
    node = Path(output('npm', 'exec', '--yes', '--prefer-offline', '--package=node@'+PIN['node'],
                       '--', 'node', '-p', 'process.execPath'))
    if output(node, '-p', 'process.versions.node') != PIN['node']:
        raise ValueError('Wrong Node version')
    output('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run')
    compiler = Path(shutil.copy2(ROOT / 'build/ziran-compile', work))
    runtime = Path(shutil.copy2(ROOT / 'build/ziran-run', work))
    files = dict(compiler=compiler, runtime=runtime, node=node, runner=Path(__file__),
                 helper=HERE / 'compiler.py', generator=HERE.parent / 'conformance/programs.ts',
                 corpus=HERE.parent / 'conformance/corpus.py', pins=HERE.parent / 'conformance/sources.json')
    inputs = {name: digest(file) for name, file in files.items()}
    source = work / 'case.mjs'
    profiles = list(select(limit))
    prepare_fixtures(work, profiles)

    def execute(name, body, imports='', *, assertions=False):
        script = name.startswith('test/')
        directory = work / Path(name).parent if script else work
        directory.mkdir(parents=True, exist_ok=True)
        reference = directory / ('reference.cjs' if script else 'reference.mjs')
        case_source = directory / ('case.js' if script else 'case.mjs')
        reference_host = ('const vm = require("node:vm");\n' if script else 'import vm from "node:vm";\n') + '''const $262 = {createRealm() {
  const context = vm.createContext({});
  return {global: vm.runInContext("this", context)};
}};
'''
        target_host = 'const $262 = {createRealm() {return {global: createRealm()};}};\n'
        # Strict Script code still permits identifiers such as await outside
        # async functions. An .mjs wrapper would impose extra Module errors.
        directive = '"use strict";\n' if script else ''
        reference.write_text(f'{reference_host}const print = x => console.log(String(x));\n{imports}\nfunction main() {{\n{directive}{body}\n}}\nmain();\n')
        case_source.write_text(f'import {{print, createRealm}} from "ziran";\n{target_host}{imports}\nexport function main() {{\n{directive}{body}\n}}\n')
        # The reference gets its own print binding outside the test function.
        try:
            code, text = check([node, '--max-old-space-size=192', reference], work)
        except subprocess.TimeoutExpired:
            code, text = 1, ''
        expected = text.removesuffix('\n')
        if code or not text or (assertions and not re.fullmatch('[1-9][0-9]*', expected)):
            error = re.search(r'^\w*Error(?: \[[A-Z0-9_]+\])?:[^\n]*', text, re.M)
            reason = (error[0].replace(work.as_uri() + '/', '').replace(str(work) + '/', '')[:250]
                      if error else 'No positive assertion count.' if assertions else 'No output.')
            return dict(id=name, status='unresolved', detail='No completed reference observation from Node. ' + reason,
                        backends={'zx':'unresolved'})
        try:
            code, text = check([compiler, 'run', case_source], work)
            actual = text.removesuffix('\n').replace(str(work)+'/', '').replace(str(ROOT)+'/', '')
        except subprocess.TimeoutExpired:
            code, actual = 1, 'Time limit exceeded'
        status = 'pass' if not code and text and actual == expected else 'fail'
        observed = repr(actual[:300]) if code or text else 'no output'
        detail = f'Node {expected!r} · ZX {observed}'
        return dict(id=name, status=status, detail=detail, backends={'zx':status}, expected=expected)

    def negative(name, body, mode):
        ref = work / ('invalid.mjs' if mode == 'module' else 'invalid.cjs')
        ref.write_text(body)
        if mode == 'module':
            code, text = check([node, '--check', ref], work)
        else:
            # --check on .cjs wraps the program and permits top-level return.
            script = 'new (require("node:vm").Script)(require("node:fs").readFileSync(process.argv[1], "utf8"))'
            code, text = check([node, '-e', script, ref], work)
        if not code or 'SyntaxError:' not in text:
            return dict(id=name, status='unresolved', detail='Node did not report SyntaxError.',
                        backends={'Ziran checker':'unresolved'})
        source.write_text(body)
        code, text = check([compiler, 'check', source], work)
        match = re.search(r'case\.mjs:(\d+):(\d+): (TS\d+):', text)
        # Count only source syntax and early-error diagnostics, never arbitrary exits.
        syntax = match and (match[3].startswith('TS1') or match[3] in EARLY_ERRORS)
        status = 'pass' if code and syntax else 'fail'
        result = match[3] if match else 'unclassified rejection' if code else 'accepted'
        return dict(id=name, status=status, detail=f'Node SyntaxError · Ziran {result}',
                    backends={'Ziran checker':status})

    if execute('control', HARNESS + 'assert.throws(TypeError,()=>{throw new TypeError();}); $DONE();')['status'] != 'pass':
        raise ValueError('Failed exception harness control')
    suites = []
    for name, count, entries in profiles:
        if name == 'parse':
            results = [negative(*case) for case in entries]
            title = 'Test262 · syntax errors'
            goal = ('Compare Node syntax rejection with a TS1xxx source diagnostic or a recognized '
                    f'early error ({", ".join(EARLY_ERRORS)}) on .mjs input. The exact parser phase is unscored.')
        else:
            done = '' if name == 'async' else '\nprint(__checks);'
            results = [execute(key, HARNESS + body + done, assertions=True) for key,body,_ in entries]
            title = 'Test262 · ' + ('async completion' if name == 'async' else 'exceptions')
            goal = 'Compare successful assertion counts in strict function bodies with a small SameValue, throws and $DONE harness. Excludes external includes.'
        scope = f'{len(results)} of {count:,} selected by SHA-256 at seed {SEED}. {goal} Node {PIN["node"]}.'
        suites.append(dict(name=name, title=title, scope=scope, results=results))
    (work / 'inner.mjs').write_text('export const value = 42;')
    results = []
    for key, (library, imports, body) in MODULES.items():
        (work / 'lib.mjs').write_text(library)
        results.append(execute(key, body, imports))
    suites.append(dict(name='modules', title='JavaScript modules', results=results,
                       scope='Two- and three-file ES module programs. Compare binding updates, aliases, re-exports and shared objects against Node.'))
    generator = '''import { generate } from './tests/coverage/conformance/programs.ts';
        console.log(JSON.stringify(Array.from({length: Number(process.argv[1])}, (_,i)=>generate(Number(process.argv[2]),i))));'''
    generated = json.loads(output(node, '--input-type=module', '-e', generator, str(iterations), str(SEED)))
    suites.append(dict(name='generated', title='Generated programs',
                       scope=f'Independent seed {SEED} for the conformance generator. Compare ZX output against Node for arithmetic, arrays, closures, BigInt and other feature combinations.',
                       results=[execute(item['id'], item['source']) for item in generated]))
    if inputs != {name: digest(file) for name,file in files.items()}:
        raise ValueError('Measured inputs changed')
    return dict(base=base, inputs=inputs, reference=PIN, measured=datetime.now(timezone.utc).isoformat(), suites=suites)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--limit', type=int, default=64)
    parser.add_argument('--iterations', type=int, default=512)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(ROOT) or min(args.limit,args.iterations)<1:
        parser.error('Specify a destination outside the checkout and positive limits')
    with tempfile.TemporaryDirectory(prefix='ziran-language-') as directory:
        report = run(Path(directory), args.limit, args.iterations)
    for suite in report['suites']:
        print(suite['title'], Counter(row['status'] for row in suite['results']))
    args.output.write_text(json.dumps(report, indent=2)+'\n')
