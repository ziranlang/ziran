#!/usr/bin/env python3
"""Publish a checked example matrix from local ZX runs, preserving input hashes."""
from datetime import datetime, timezone
import json
from pathlib import Path
import sys
from generate import HERE, ROOT, LANGS, inventory
from verify import digest

rows = json.loads(Path(sys.argv[1]).read_text())
aggregate = json.loads(Path(sys.argv[2]).read_text())
entries = inventory()
expected = {(entry['module'], lang) for entry in entries for lang in LANGS}
if {row['language'] for row in aggregate} != set(LANGS) or len(aggregate) != len(LANGS):
    raise SystemExit('All six aggregate frontend results are required')
if {(row['module'], row['language']) for row in rows} != expected or len(rows) != len(expected):
    raise SystemExit('A complete, unique matrix is required')
for row in rows + aggregate:
    if digest(ROOT / row['source']) != row['source_sha256']:
        raise SystemExit('Example changed after verification: ' + row['source'])
for row in rows:
    entry = next(entry for entry in entries if entry['module'] == row['module'])
    if digest(ROOT / 'modules' / entry['source']) != row['module_sha256']:
        raise SystemExit('Module changed after verification: ' + entry['source'])
report = dict(verified_at=datetime.now(timezone.utc).isoformat(),
              runner='./ziran run', target='Linux ZX interpreter',
              compiler_sha256=digest(ROOT / 'build/ziran-compile'),
              runner_sha256=digest(ROOT / 'build/ziran-run'),
              modules=rows, aggregate=aggregate)
# Logs stay outside Git. Preserve status, inputs and per-cell diagnostics.
for row in rows + aggregate:
    row.pop('log', None)
(HERE / 'verification.json').write_text(json.dumps(report, indent=2) + '\n')
lines = ['# Local example matrix', '',
         'Generated from local ZX executions by `report.py`. See `verification.json` for source hashes, target, timestamp and diagnostics.', '',
         'P = asserted behavior passed; C = constants passed, real dialog behavior blocked; F = failed.', '',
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
          'Real message dialogs remain unverified because `tkinter_messagebox.c` returns prebound replies without invoking Tk. Constant checks do not establish dialog behavior.', '']
(HERE / 'MATRIX.md').write_text('\n'.join(lines))
print('Published examples/python-libs/MATRIX.md and verification.json')
