#!/usr/bin/env python3
"""Verify the six complete entry points on isolated private displays."""
import argparse
import json
import os
from pathlib import Path
import tempfile
from generate import ROOT, HERE, LANGS, inventory
from verify import FILES, measure
from run_support import private_dialogs

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--language', choices=LANGS, action='append')
parser.add_argument('--output', type=Path, help='Evidence directory outside the checkout')
args = parser.parse_args()
output = args.output or Path(tempfile.mkdtemp(prefix='zx-python-main-'))
if output.resolve().is_relative_to(ROOT):
    parser.error('Store run evidence outside the checkout')
output.mkdir(parents=True, exist_ok=True)
rows = []
entries = inventory()
modules = {ROOT / 'modules' / entry['source'] for entry in entries}
for language in args.language or LANGS:
    source = HERE / FILES[language]
    log = output / (language + '.log')
    env = dict(os.environ)
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    env['HARMONY_DESKTOP_RECOVERY'] = '0'
    command = private_dialogs([str(ROOT / 'ziran'), 'run', str(source)])
    code, inputs = measure(command, log, env, source, modules)
    with log.open() as stream:
        markers = {line.strip() for line in stream if line.startswith('PASS ')}
    expected = {f'PASS {entry["module"]} -> modules/{entry["source"]}' for entry in entries}
    status = 'passed' if code == 0 and markers == expected else 'failed'
    rows.append(dict(language=language, status=status, exit_code=code,
                     source=str(source.relative_to(ROOT)), **inputs,
                     verified_entries=len(markers & expected), log=str(log)))
    print(language, status, len(markers & expected), 'entries', 'log:', log, flush=True)
(output / 'results.json').write_text(json.dumps(rows, indent=2) + '\n')
print('Evidence:', output)
raise SystemExit(int(any(row['status'] != 'passed' for row in rows)))
