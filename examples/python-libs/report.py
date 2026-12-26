#!/usr/bin/env python3
"""Publish a checked example matrix from local ZX runs, preserving input hashes."""
from datetime import datetime, timezone
import argparse
import json
import re
from pathlib import Path
import sys
from generate import HERE, ROOT, LANGS, inventory
from verify import digest

def focused(modules, paths, aggregate_path):
    entries = inventory()
    known = {entry['module']: entry for entry in entries}
    if set(modules) - set(known):
        raise SystemExit('Unknown module filter')
    rows = [row for path in paths for row in json.loads(path.read_text())]
    expected = {(name, lang) for name in modules for lang in LANGS}
    if {(row['module'], row['language']) for row in rows} != expected or len(rows) != len(expected):
        raise SystemExit('Require exactly six unique frontend results per selected module')
    for row in rows:
        entry = known[row['module']]
        for key in ('compiler_sha256', 'runner_sha256'):
            if not row.get(key):
                raise SystemExit('Missing stable tool hash: ' + row['source'])
        if digest(ROOT / row['source']) != row['source_sha256']:
            raise SystemExit('Example changed after verification: ' + row['source'])
        if digest(ROOT / 'modules' / entry['source']) != row['module_sha256']:
            raise SystemExit('Module changed after verification: ' + entry['source'])
        for path, sha in row.get('inputs', {}).items():
            if digest(ROOT / path) != sha:
                raise SystemExit('Input changed after verification: ' + path)
        row.pop('log', None)
    aggregate = None
    if aggregate_path:
        aggregate = json.loads(aggregate_path.read_text())
        if len(aggregate) != len(LANGS) or {row['language'] for row in aggregate} != set(LANGS):
            raise SystemExit('All six aggregate frontend results are required')
        for row in aggregate:
            if (row['status'] != 'passed' or row['verified_entries'] != len(entries)
                    or not row.get('compiler_sha256') or not row.get('runner_sha256')
                    or digest(ROOT / row['source']) != row['source_sha256']
                    or any(digest(ROOT / name) != sha for name, sha in row['inputs'].items())):
                raise SystemExit('Incomplete or stale aggregate evidence: ' + row['source'])
            row.pop('log', None)
    path = HERE / 'verification.json'
    report = json.loads(path.read_text())
    report['modules'] = [row for row in report['modules'] if row['module'] not in modules] + rows
    now = datetime.now(timezone.utc).isoformat()
    if aggregate:
        report['aggregate'] = aggregate
        report['aggregate_verified_at'] = now
    report['focused_checks'] = [check for check in report.get('focused_checks', []) if check['module'] not in modules] + [
        dict(module=name, verified_at=now,
             scope='Six independent frontend programs. Unselected modules retain their original input hashes.')
        for name in modules]
    path.write_text(json.dumps(report, indent=2) + '\n')
    path = HERE / 'MATRIX.md'
    text = path.read_text()
    for name in modules:
        entry = known[name]
        cells = []
        for lang in LANGS:
            row = next(row for row in rows if row['module'] == name and row['language'] == lang)
            cells.append('F' if row['status'] != 'passed' else 'C' if row['limited'] else 'P')
        line = '| `' + name + '` | [' + entry['source'] + '](../../modules/' + entry['source'] + ') | ' + ' | '.join(cells) + ' |'
        previous = next((line for line in text.splitlines() if line.startswith('| `' + name + '` |')), None)
        if previous:
            text = text.replace(previous, line)
        else:
            at = text.index('\nThe six complete entry points:')
            text = text[:at] + line + '\n' + text[at:]
    note = ('The complete entry-point results above retain their earlier input hashes. '
            'The current inventory contains ' + str(len(entries)) +
            ' entries. This focused update did not rerun the aggregate programs.')
    text = re.sub(r'\nThe complete entry-point results above retain their earlier input hashes\.[^\n]*\n', '\n', text)
    if aggregate:
        summary = ', '.join(f"{row['language']} passed ({row['verified_entries']} entries)" for row in aggregate)
        text = re.sub(r'The six complete entry points:[^\n]*', 'The six complete entry points: ' + summary + '.', text)
        text = text.replace('Earlier rows\nand complete entry-point results retain their original hashes and run scope.',
                            'Earlier individual rows retain their original hashes and run scope.')
        text = text.rstrip() + '\n'
    else:
        text = text.rstrip() + '\n\n' + note + '\n'
    path.write_text(text)
    print('Updated focused matrix rows: ' + ', '.join(modules))


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--module', action='append')
parser.add_argument('--aggregate-results', type=Path, help='Refresh all six complete programs alongside selected modules')
parser.add_argument('results', type=Path, nargs='+')
args = parser.parse_args()
if args.module:
    focused(args.module, args.results, args.aggregate_results)
    raise SystemExit(0)
if args.aggregate_results or len(args.results) != 2:
    parser.error('Full reporting requires module and aggregate results')

rows = json.loads(args.results[0].read_text())
aggregate = json.loads(args.results[1].read_text())
entries = inventory()
expected = {(entry['module'], lang) for entry in entries for lang in LANGS}
if {row['language'] for row in aggregate} != set(LANGS) or len(aggregate) != len(LANGS):
    raise SystemExit('All six aggregate frontend results are required')
if {(row['module'], row['language']) for row in rows} != expected or len(rows) != len(expected):
    raise SystemExit('A complete, unique matrix is required')
for row in rows + aggregate:
    if not row.get('compiler_sha256') or not row.get('runner_sha256'):
        raise SystemExit('Missing stable compiler or runner evidence: ' + row['source'])
    if digest(ROOT / row['source']) != row['source_sha256']:
        raise SystemExit('Example changed after verification: ' + row['source'])
for row in rows:
    entry = next(entry for entry in entries if entry['module'] == row['module'])
    if digest(ROOT / 'modules' / entry['source']) != row['module_sha256']:
        raise SystemExit('Module changed after verification: ' + entry['source'])
report = dict(verified_at=datetime.now(timezone.utc).isoformat(),
              runner='./ziran run', target='Linux ZX interpreter',
              modules=rows, aggregate=aggregate)
# Logs stay outside Git. Preserve status, inputs and per-cell diagnostics.
for row in rows + aggregate:
    row.pop('log', None)
(HERE / 'verification.json').write_text(json.dumps(report, indent=2) + '\n')
lines = ['# Local example matrix', '',
         'Generated from local ZX executions by `report.py`. See `verification.json` for source hashes, target, timestamp and diagnostics.', '',
         'P = asserted behavior passed; C = limited checks only; F = failed.', '',
         '| Python import / builtin surface | SDK source | Python | TS | JS | Lua | C99 | Java |',
         '| --- | --- | --- | --- | --- | --- | --- | --- |']
for entry in entries:
    cells = []
    for lang in LANGS:
        row = next(row for row in rows if row['module'] == entry['module'] and row['language'] == lang)
        status = 'F' if row['status'] != 'passed' else 'C' if row['limited'] else 'P'
        cells.append(status)
    lines.append('| `' + entry['module'] + '` | [' + entry['source'] + '](../../modules/' + entry['source'] + ') | ' + ' | '.join(cells) + ' |')
lines += ['', 'The six complete entry points: ' + ', '.join(row['language'] + ' ' + row['status'] + ' (' + str(row['verified_entries']) + ' entries)' for row in aggregate) + '.', '',
          'The Tk examples verify No and Cancel responses from real dialogs on a private display.', '']
(HERE / 'MATRIX.md').write_text('\n'.join(lines))
print('Published examples/python-libs/MATRIX.md and verification.json')
