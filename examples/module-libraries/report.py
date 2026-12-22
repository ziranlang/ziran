#!/usr/bin/env python3
"""Publish the exact SDK example matrix from complete, hash-checked local runs."""
import argparse
from collections import Counter
from datetime import datetime, timezone
import importlib.util
import hashlib
import json
from pathlib import Path
import sys

import generate as examples


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def unexercised():
    reasons = {}
    for path in sorted(examples.HERE.glob('specs_*.py')):
        spec = importlib.util.spec_from_file_location(path.stem, path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        reasons.update(getattr(module, 'UNEXERCISED', {}))
    return reasons


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('results', type=Path, nargs='+', help='Complete runs or newer replacement cells')
    parser.add_argument('--spec', action='append', help='Include an operation group; repeat for a verified milestone')
    parser.add_argument('--module', action='append', help='Replace only these complete six-frontend cells; retain dated historical evidence for other entries')
    args = parser.parse_args()
    groups = args.spec or [path.stem.removeprefix('specs_') for path in sorted(examples.HERE.glob('specs_*.py'))]
    operations = {}
    for group in groups:
        additions = examples.specs(group)
        if not additions:
            parser.error('Unknown or empty operation group: ' + group)
        if set(operations) & set(additions):
            parser.error('Duplicate operation group ownership: ' + group)
        operations.update(additions)
    entries = examples.inventory()
    known = {entry['module']: entry for entry in entries}
    if set(operations) - set(known):
        raise SystemExit('Unknown spec keys: ' + repr(set(operations) - set(known)))
    cells = {}
    retained = {}
    if args.module:
        if args.spec:
            parser.error('--module retains the full matrix; do not combine with --spec')
        previous = json.loads((examples.HERE / 'verification.json').read_text())
        for row in previous['modules']:
            if row['module'] not in args.module:
                row = dict(row)
                retained[row['module'], row['language']] = row
        cells.update(retained)
    for path in args.results:
        for row in json.loads(path.read_text()):
            if args.module and row['module'] not in args.module:
                parser.error('Replacement result is outside --module: ' + row['module'])
            cells[row['module'], row['language']] = row
    expected = {(name, lang) for name in operations for lang in examples.LANGS}
    if args.module:
        unknown = set(args.module) - set(operations)
        if unknown:
            parser.error('Unknown operation examples: ' + repr(unknown))
        expected = set(retained) | {(name, lang) for name in args.module for lang in examples.LANGS}
    if set(cells) != expected:
        raise SystemExit('Require exactly all generated entry/frontend cells; missing=' + repr(expected - set(cells)))
    rows = []
    for key in sorted(cells):
        row = dict(cells[key])
        if key in retained:
            rows.append(row)
            continue
        if args.module:
            row['verified_at'] = datetime.now(timezone.utc).isoformat()
        for path, sha in row.get('inputs', {}).items():
            if digest(examples.ROOT / path) != sha:
                raise SystemExit('Input changed after verification: ' + path)
        if not row.get('inputs'):
            raise SystemExit('Reverify to record binding and helper inputs: ' + repr(key))
        if digest(examples.ROOT / row['source']) != row['source_sha256']:
            raise SystemExit('Example changed after verification: ' + row['source'])
        entry = known[row['module']]
        if digest(examples.ROOT / 'modules' / entry['source']) != row['module_sha256']:
            raise SystemExit('Module changed after verification: ' + entry['source'])
        row['package'] = entry['package']
        row['entry'] = entry['entry']
        row['module_source'] = 'modules/' + entry['source']
        row['assertions'] = sum(expected is not None or source.startswith('then_equal(')
                                for source, expected in operations[row['module']])
        row['operations'] = [source for source, _ in operations[row['module']]]
        row.pop('log', None)
        rows.append(row)
    counts = {lang: dict(Counter(row['status'] for row in rows if row['language'] == lang)) for lang in examples.LANGS}
    reasons = unexercised()
    limitations = {name: reason for module in examples.spec_modules() for name, reason in getattr(module, 'UNEXERCISED', {}).items() if name in module.CASES}
    for row in rows:
        if row['module'] in limitations:
            row['limitations'] = limitations[row['module']]
    inventory = []
    for entry in entries:
        item = dict(entry)
        item['example'] = entry['module'] in operations
        if item['example'] and entry['module'] in limitations:
            item['limitations'] = limitations[entry['module']]
        if not item['example']:
            item['unexercised'] = reasons.get(entry['module'], 'No representative standalone example authored in this batch; behavior remains untested.')
        inventory.append(item)
    (examples.HERE / 'inventory.json').write_text(json.dumps(inventory, indent=2) + '\n')
    report = dict(verified_at=datetime.now(timezone.utc).isoformat(), runner='./ziran run',
                  target='Linux ZX interpreter, private Xvfb', library_entries=len(entries),
                  spec_groups=groups,
                  example_entries=len(operations), unexercised_entries=len(entries) - len(operations),
                  matrix=counts, modules=rows)
    report['pending_evidence'] = sorted(set(operations) - {row['module'] for row in rows})
    if args.module:
        report['updated_at'] = report['verified_at']
        report['verified_at'] = previous['verified_at']
        report['refreshed_modules'] = sorted(args.module)
        report['retained_evidence'] = 'Rows without verified_at retain the full matrix verified_at date; their inputs were not reverified in this update.'
    (examples.HERE / 'verification.json').write_text(json.dumps(report, indent=2) + '\n')
    lines = ['# Shared SDK example matrix', '',
             'Local Linux ZX executions. P = asserted behavior passed; F = real run failed; U = no verified example evidence. U is not a pass or a proven implementation defect.', '',
             f'{len(operations)} example entries / {len(entries)} manifest library entries outside the Python compatibility inventory.', '',
             '| SDK package:entry | Source | Python | TS | JS | Lua | C99 | Java |',
             '| --- | --- | --- | --- | --- | --- | --- | --- |']
    for entry in entries:
        cells_text = [('P' if cells[entry['module'], lang]['status'] == 'passed' else 'F') if (entry['module'], lang) in cells else 'U' for lang in examples.LANGS]
        lines.append('| `' + entry['package'] + ':' + entry['entry'] + '` | [' + entry['source'] + '](../../modules/' + entry['source'] + ') | ' + ' | '.join(cells_text) + ' |')
    lines += ['', 'Per frontend: ' + '; '.join(lang + ' ' + str(counts[lang]) for lang in examples.LANGS) + '.', '',
              'See `verification.json` for exact input hashes and failing compiler/runtime diagnostics; see `inventory.json` for unexercised entry notes. All statuses describe these examples, not every member of a library.', '']
    (examples.HERE / 'MATRIX.md').write_text('\n'.join(lines))
    print(json.dumps(report['matrix'], indent=2))
    print('Unexercised:', report['unexercised_entries'])


if __name__ == '__main__':
    main()
