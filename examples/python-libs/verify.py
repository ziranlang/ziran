#!/usr/bin/env python3
"""Run independent examples through this checkout's ZX runner; write real evidence."""
import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import tempfile
import time
from generate import HERE, ROOT, LANGS, inventory
from run_support import execute

FILES = dict(zip(LANGS, ('main.py', 'main.ts', 'main.js', 'main.lua', 'main.c', 'Main.java')))


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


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
            if module in ('tkinter', 'tkinter.ttk'):
                for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
                    env.pop(key, None)
                env['HARMONY_DESKTOP_RECOVERY'] = '0'
                command = ['xvfb-run', '-a', *command]
            log = destination / (module + '.' + lang + '.log')
            began = time.monotonic()
            code = execute(command, log, ROOT, env)
            with log.open('rb') as stream:
                stream.seek(max(0, log.stat().st_size - 5000))
                tail = stream.read().decode('utf-8', errors='replace')
            marker = f'PASS {module} -> modules/{entry["source"]}'
            status = 'passed' if code == 0 and marker in tail else 'failed'
            row = dict(module=module, language=lang, status=status, exit_code=code,
                       limited=entry['limit'], source=str(source.relative_to(ROOT)),
                       source_sha256=digest(source), module_sha256=digest(ROOT / 'modules' / entry['source']),
                       seconds=round(time.monotonic() - began, 3), log=str(log), diagnostic=tail if status == 'failed' else '')
            results.append(row)
            print(f'{module:24} {lang:7} {status}' + (' (constants only)' if entry['limit'] else ''), flush=True)
            (destination / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
    print('Matrix:', {lang: dict(Counter(r['status'] for r in results if r['language'] == lang)) for lang in LANGS})
    print(f'Evidence: {destination}; elapsed {time.time() - start:.1f}s')
    return int(any(r['status'] != 'passed' for r in results))


if __name__ == '__main__':
    raise SystemExit(main())
