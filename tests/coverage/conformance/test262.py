#!/usr/bin/env python3
"""Run Test262 with its own harness, not only the files of the SameValue adapter.

    python3 tests/coverage/conformance/test262.py [-n EVERY] [-o REPORT.json] [PATH...]

PATH selects files by the start of their name, such as test/language/statements.
-n 10 takes every tenth file, chosen by the hash of its name. Each file runs in
the interpreter, as the body of a function after the harness files it asks for, and
once: strictly, unless it is for sloppy mode only. A file that must be rejected
passes when the compiler rejects it, or when it throws the error it names.
Nothing here compares with another engine; the assertions are Test262's own.

test262-failures.txt lists every file that fails. A run prints only what differs from
it for the files it took, and fails when a file is new; --record writes the differences
into it. -n 8 --part 3 takes the fourth of eight parts, which together are every file.
"""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import resource
import shutil
import subprocess
import tarfile
import tempfile

import corpus

ROOT = Path(__file__).resolve().parents[3]
KNOWN = Path(__file__).with_name('test262-failures.txt')
HOST = '''import { print, createRealm, runScript } from "ziran";
'''
SETUP = '''
const $262 = {
  createRealm() { return { global: createRealm() }; },
  detachArrayBuffer(buffer) { if (!buffer.detached) buffer.transfer(); },
  gc() {}
};
let $done = false;
function $DONE(error) {
  if ($done) return;
  $done = true;
  if (error) {
    print(String(error));
    throw error;
  }
  print("Test262:AsyncTestComplete");
}
'''
# Test262Error is no Error, so the runner alone would not show its message.
MAIN = '''export function main() {
  try {
    test();
    print("Test262:End");
  } catch (error) {
    print(String(error));
    throw error;
  }
}
'''
# Hosts without these are allowed to leave the files out.
SKIPPED = {'IsHTMLDDA', 'host-gc-required', 'CanBlockIsFalse', 'CanBlockIsTrue'}


def read(*, original=False, resources=None):
    spec = corpus.SOURCES['test262']
    url = f"https://codeload.github.com/{spec['repo']}/tar.gz/{spec['revision']}"
    files, harness = {}, {}
    with tarfile.open(corpus.fetch(url, spec['archive']), 'r|gz') as archive:
        for entry in archive:
            name = entry.name.partition('/')[2]
            if not entry.isfile():
                continue
            if resources is not None and re.fullmatch(
                    r'test/(?:[^/]+/)*[^/]+_FIXTURE(?:\.(?:json|txt|bin|png))?', name):
                # Keep file bytes opaque. An empty file is a valid resource.
                resources[name] = archive.extractfile(entry).read()
            elif name.endswith('.js'):
                if name.startswith('harness/'):
                    harness[name[8:]] = archive.extractfile(entry).read().decode()
                elif name.startswith('test/'):
                    files[name] = archive.extractfile(entry).read().decode('utf-8', 'surrogatepass')
    if original:
        return files, harness
    # These subclasses come from `new Function`, whose text no compiler sees in advance.
    file = 'resizableArrayBufferUtils.js'
    harness[file] = re.sub(r"= subClass\('(\w+)'\)", r'= class My\1 extends \1 {}', harness[file])
    return files, harness


def metadata(source):
    text = re.search(r'/\*---(.*?)---\*/', source, re.S)
    text = re.sub(r'\r\n?', '\n', text[1]) if text else ''

    def items(key):
        found = re.search(rf'^\s*{key}:\s*\[(.*?)\]', text, re.S | re.M)
        if found:
            return [x.strip() for x in found[1].split(',') if x.strip()]
        found = re.search(rf'^\s*{key}:[ \t]*\r?\n((?:[ \t]+-.*(?:\r?\n|$))+)', text, re.M)
        return re.findall(r'-\s*(\S+)', found[1]) if found else []
    negative = re.search(r'^negative:\s*\n((?:[ \t]+.*\n?)+)', text, re.M)
    return dict(flags=set(items('flags')), includes=items('includes'), features=set(items('features')),
                negative=dict(re.findall(r'(phase|type):\s*(\w+)', negative[1])) if negative else None)


def left_out(name, data):
    """Why a file does not run, or None."""
    if name.endswith('_FIXTURE.js'):
        return 'helper of other files'
    if not name.startswith(('test/language/', 'test/built-ins/')):
        return 'directory ' + name.split('/')[1]
    if 'raw' in data['flags']:
        return 'raw script'
    if data['features'] & SKIPPED or data['flags'] & SKIPPED:
        return 'needs a host that this is not'
    return None


def program(source, data, harness):
    strict = '' if 'noStrict' in data['flags'] else '"use strict";\n'
    module = 'module' in data['flags']
    if data['negative'] and data['negative'].get('phase') == 'parse':
        return source if module else strict + source
    names = ['sta.js', 'assert.js', *data['includes']]
    # globalThis brings the page's window along, so only the files that ask get it.
    host = SETUP
    if '$262.global' in source or 'fnGlobalObject.js' in names:
        host += '$262.global = globalThis;\n'
    if 'asyncHelpers.js' in names:
        host += 'globalThis.$DONE = $DONE;\n'
    host += '\n'.join(harness[name] for name in dict.fromkeys(names)) + '\n'
    if module:
        return HOST + host + source + '\n;print("Test262:End");\n'
    # Outside functions, `this` is the global object of a script.
    main = MAIN.replace('test()', 'test.call(globalThis)') if re.search(r'\bthis\b', source) else MAIN
    return HOST + 'function test() {\n' + strict + host + source + '\n}\n' + main


def helpers(name, source, files, resources=None):
    """The files beside a test that it or its helpers import, by their path from it."""
    found, queue = {}, [(name, source)]
    while queue:
        owner, text = queue.pop()
        for path in re.findall(r"""['"](\.{1,2}/[^'"]+)['"]""", text):
            target = os.path.normpath(os.path.join(os.path.dirname(owner), path))
            if target == name or target in found:
                continue
            if target in files:
                found[target] = files[target]
                queue.append((target, files[target]))
            elif resources is not None and target in resources:
                # Transport bytes as JSON octets. Never scan data for further imports.
                found[target] = list(resources[target])
    return found


def limits():
    resource.setrlimit(resource.RLIMIT_DATA, (4 << 30, 4 << 30))
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


def execute(command, environment, seconds):
    return subprocess.run(command, capture_output=True, env=environment, timeout=seconds, preexec_fn=limits)


def run(name, source, data, harness, files, tools, folder):
    """The stage at which a file failed and the message, or None."""
    negative = data['negative']
    folder = folder / hashlib.sha256(name.encode()).hexdigest()[:20]
    file, image = folder / name, folder / 'test.zx'
    environment = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
    for path, text in {**helpers(name, source, files), name: program(source, data, harness)}.items():
        (folder / path).parent.mkdir(parents=True, exist_ok=True)
        (folder / path).write_text(text, errors='surrogatepass')
    try:
        built = execute([tools[0], 'source', str(file)], environment, 60)
        error = built.stderr.decode(errors='replace').replace(str(folder) + '/', '')
        if built.returncode < 0:
            return 'compiler crash', error
        if negative and negative.get('phase') in ('parse', 'resolution', 'early'):
            return None if built.returncode else ('accepted', negative.get('type', ''))
        if built.returncode:
            return 'compiler', error
        image.write_bytes(built.stdout)
        ran = execute([tools[1], str(image)], environment, 20)
        error = (ran.stdout + ran.stderr).decode(errors='replace')
        if ran.returncode < 0:
            return 'crash', error
        if negative:
            # Test262Error is no Error, so the runner cannot name it when a module throws it.
            named = negative['type'] in error or 'uncaught object value' in error
            return None if ran.returncode and named else ('accepted', error)
        # A promise that nobody handles fails the program after the test ended well.
        if 'async' not in data['flags']:
            return None if b'Test262:End' in ran.stdout else ('run', error)
        if b'Test262:AsyncTestComplete' in ran.stdout:
            return None
        return 'run' if ran.returncode else 'never done', error
    except subprocess.TimeoutExpired:
        return 'timeout', ''
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def differences(ran, failed, record):
    """The files that began to fail, after telling both directions and recording them."""
    known = set(KNOWN.read_text().split()) if KNOWN.exists() else set()
    new, passing = sorted(failed - known), sorted((known & ran) - failed)
    for title, names in ('now passing', passing), ('now failing', new):
        print(f'{len(names)} {title}', *names[:200], sep='\n  ')
    if record:
        # Several parts may end at the same time.
        with open(KNOWN, 'a+') as file:
            fcntl.flock(file, fcntl.LOCK_EX)
            file.seek(0)
            names = set(file.read().split()) - ran | failed
            file.seek(0)
            file.truncate()
            file.write('\n'.join(sorted(names)) + '\n')
    return [] if record else new


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('-n', type=int, default=1, help='take every Nth file')
    parser.add_argument('--part', type=int, default=0, help='which of those EVERY parts, from 0')
    parser.add_argument('-j', type=int, default=4)
    parser.add_argument('-o', type=Path, help='write every failure as JSON')
    parser.add_argument('--negative', action='store_true', help='only the files that must be rejected')
    parser.add_argument('--again', type=Path, help='only the failures of an earlier report')
    parser.add_argument('--record', action='store_true', help='write the list of known failures')
    parser.add_argument('paths', nargs='*')
    options = parser.parse_args()
    again = options.again and {row['id'] for row in json.loads(options.again.read_text())['failures']}
    files, harness = read()
    chosen, out = [], Counter()
    for name, source in files.items():
        if options.paths and not name.startswith(tuple(options.paths)):
            continue
        data = metadata(source)
        if again and name not in again or options.negative and not data['negative']:
            continue
        reason = left_out(name, data)
        if reason:
            out[reason] += 1
        elif int(hashlib.sha256(name.encode()).hexdigest()[:8], 16) % options.n == options.part:
            chosen.append((name, source, data))
    with tempfile.TemporaryDirectory(prefix='ziran-test262-') as folder:
        folder = Path(folder).resolve()
        shutil.copy(ROOT / 'build/zx-html.so', folder)
        tools = [shutil.copy(ROOT / 'build' / tool, folder) for tool in ('ziran-compile', 'ziran-run')]
        with ThreadPoolExecutor(options.j) as pool:
            results = list(pool.map(lambda case: run(*case, harness, files, tools, folder), chosen))
    failures = [dict(id=case[0], stage=result[0], detail=result[1][-600:])
                for case, result in zip(chosen, results) if result]
    groups, failed = Counter(), Counter()
    group = lambda name: '/'.join(name.split('/')[1:3])
    for case in chosen:
        groups[group(case[0])] += 1
    for failure in failures:
        failed[group(failure['id'])] += 1
    for name, count in groups.most_common():
        print(f'{name}  {count - failed[name]}/{count}')
    print('\nleft out:', ', '.join(f'{count} {reason}' for reason, count in out.most_common()) or 'none')
    print(f'{len(files)} files, {len(chosen)} run, {len(chosen) - len(failures)} passed, {len(failures)} failed')
    if options.o:
        options.o.write_text(json.dumps(dict(run=len(chosen), left_out=out, failures=failures), indent=1))
    new = differences({case[0] for case in chosen}, {row['id'] for row in failures}, options.record)
    raise SystemExit(bool(new))


if __name__ == '__main__':
    main()
