#!/usr/bin/env python3
"""Run independent examples through this checkout's ZX runner; write real evidence."""
import argparse
from collections import Counter
import hashlib
import json
import os
import re
from pathlib import Path
import tempfile
import time
from generate import HERE, ROOT, LANGS, inventory
from run_support import execute, private_dialogs

FILES = dict(zip(LANGS, ('main.py', 'main.ts', 'main.js', 'main.lua', 'main.c', 'Main.java')))


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def module_inputs(source):
    """Retain the C99 source and its local header dependencies in the receipt."""
    found = set()

    def visit(path):
        path = path.resolve()
        if path in found:
            return
        found.add(path)
        for name in re.findall(r'^\s*#\s*include\s*"([^"\n]+)"', path.read_text(), re.MULTILINE):
            visit(path.parent / name)

    visit(source)
    return sorted(found)


def measure(command, log, env, source, modules):
    # A concurrent build can replace either executable between examples.
    # Keep each observation tied to the exact files present for its whole run.
    build = Path(env.get('BUILD_DIR', ROOT / 'build'))
    if not build.is_absolute():
        build = ROOT / build
    paths = [build / 'ziran-compile', build / 'ziran-run', source, *modules]
    before = [digest(path) if path.exists() else None for path in paths]
    code = execute(command, log, ROOT, env)
    after = [digest(path) for path in paths]
    if before != after:
        changed = [str(path) for path, a, b in zip(paths, before, after) if a != b]
        print('Inputs changed during execution:', ', '.join(changed), flush=True)
        return 125, {}
    return code, dict(compiler_sha256=before[0], runner_sha256=before[1],
                      source_sha256=before[2],
                      inputs={str(path.relative_to(ROOT)): sha for path, sha in zip(paths[3:], before[3:])})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', action='append')
    parser.add_argument('--language', action='append', choices=LANGS)
    parser.add_argument('--output', type=Path, help='Evidence directory outside the checkout')
    args = parser.parse_args()
    destination = args.output or Path(tempfile.mkdtemp(prefix='zx-python-examples-'))
    if destination.resolve().is_relative_to(ROOT):
        parser.error('Store run evidence outside the checkout')
    destination.mkdir(parents=True, exist_ok=True)
    entries = inventory()
    if json.loads((HERE / 'inventory.json').read_text()) != entries:
        raise SystemExit('Import/package inventory changed; regenerate examples')
    if args.module and set(args.module) - {entry['module'] for entry in entries}:
        parser.error('Unknown module filter')
    results = []
    start = time.time()
    for entry in entries:
        module = entry['module']
        if args.module and module not in args.module:
            continue
        for lang in args.language or LANGS:
            source = HERE / 'entries' / module.replace('.', '_') / FILES[lang]
            command = [str(ROOT / 'ziran'), 'run', str(source)]
            env = dict(os.environ)
            if module in ('tkinter', 'tkinter.ttk', 'tkinter.messagebox'):
                for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
                    env.pop(key, None)
                env['HARMONY_DESKTOP_RECOVERY'] = '0'
                command = private_dialogs(command) if module == 'tkinter.messagebox' else [str(ROOT / 'tools/private-display'), *command]
            log = destination / (module + '.' + lang + '.log')
            began = time.monotonic()
            module_source = ROOT / 'modules' / entry['source']
            folder = source.parent
            checked = [*module_inputs(module_source), HERE / 'values.c',
                       folder / 'binding.c', folder / 'java.bindings']
            code, inputs = measure(command, log, env, source, checked)
            with log.open('rb') as stream:
                stream.seek(max(0, log.stat().st_size - 5000))
                tail = stream.read().decode('utf-8', errors='replace')
            marker = f'PASS {module} -> modules/{entry["source"]}'
            status = 'passed' if code == 0 and marker in tail else 'failed'
            row = dict(module=module, language=lang, status=status, exit_code=code,
                       limited=entry['limit'], source=str(source.relative_to(ROOT)),
                       **inputs, module_sha256=digest(module_source),
                       seconds=round(time.monotonic() - began, 3), log=str(log), diagnostic=tail if status == 'failed' else '')
            results.append(row)
            print(f'{module:24} {lang:7} {status}' + (' (constants only)' if entry['limit'] else ''), flush=True)
            (destination / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
    print('Matrix:', {lang: dict(Counter(r['status'] for r in results if r['language'] == lang)) for lang in LANGS})
    print(f'Evidence: {destination}; elapsed {time.time() - start:.1f}s')
    return int(any(r['status'] != 'passed' for r in results))


if __name__ == '__main__':
    raise SystemExit(main())
