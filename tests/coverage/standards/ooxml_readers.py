#!/usr/bin/env python3
"""Measure native OOXML readers. Use --refresh [--cache DIR] to rebuild inventories.

The cache holds the original ecma{1,2,4}.zip publications from office-pins.json.
Ordinary measurements are offline. Schema declarations and observable reader
contracts are separate, so opening a package cannot credit its entire schema.
"""
import argparse
from datetime import datetime, timezone
from hashlib import sha256
import io
import json
from pathlib import Path
import subprocess
import tempfile
from urllib.request import urlopen
import zipfile

import formats
import office

ROOT = formats.ROOT
HERE = Path(__file__).resolve()
COVERAGE = HERE.parents[1]
KINDS = {'docx': ('WordprocessingML', 17, 'wml.xsd'),
         'pptx': ('PresentationML', 19, 'pml.xsd')}
COMMON = {
    'text': 'Read deflated Unicode text and XML character references',
    'strict': 'Read Strict namespace text',
    'runs': 'Join adjacent runs and preserve spaces',
    'paragraphs': 'Preserve paragraph boundaries and empty paragraphs',
    'break': 'Preserve explicit line breaks',
    'target': 'Resolve a relocated main part through the package relationship',
    'missing': 'Reject a missing main part',
    'external': 'Reject an external main part',
    'malformed': 'Reject malformed main XML',
    'foreign': 'Reject an unrelated root namespace',
    'crc': 'Reject an incorrect main part CRC',
}
SPECIFIC = {
    'docx': {'tab': 'Preserve a tab between words', 'deleted': 'Omit deleted runs',
             'link': 'Read hyperlink display text', 'table': 'Read table cells in row order'},
    'pptx': {'order': 'Follow slide IDs independently of ZIP and relationship order',
             'missing-slide': 'Reject an unresolved slide ID',
             'external-slide': 'Reject an external slide target',
             'shapes': 'Read separate shape text bodies in document order'},
}


def sources(name):
    language, clause, _ = KINDS[name]
    pins = [office.SOURCES[key].copy() for key in office.OFFICE['xlsx']]
    pins[0]['name'] = f'ECMA-376 Part 1 · {language}, clause {clause} (ZIP)'
    pins[2]['name'] = 'ECMA-376 Part 4 · Transitional schemas (ZIP)'
    return pins


def contracts(name):
    return [dict(id='reader/' + key, name=label, category='Native text reader',
                 url=office.reference('xlsx')) for key, label in (COMMON | SPECIFIC[name]).items()]


def declarations(cache):
    from refresh_formats import schema
    for key in office.OFFICE['xlsx']:
        pin = office.SOURCES[key]
        if cache:
            data = (cache / key).read_bytes()
        else:
            with urlopen(pin['url'], timeout=120) as response:
                data = response.read()
        if sha256(data).hexdigest() != pin['sha256']:
            raise ValueError(f'Changed publication {key}')
        with zipfile.ZipFile(io.BytesIO(data)) as publication:
            member, = [m for m in publication.namelist() if 'XMLSchema' in m]
            with zipfile.ZipFile(io.BytesIO(publication.read(member))) as archive:
                for file in sorted(archive.namelist()):
                    if file.endswith('.xsd') and file != 'sml.xsd':
                        category = f'{key}/{file}'
                        for label in sorted(set(schema(archive.read(file)))):
                            yield dict(id=f'{category}/{label}', name=label, category=category,
                                       url=pin['url'])


def inventory(name, path, rows):
    if rows is not None:
        other = 'pml.xsd' if name == 'docx' else 'wml.xsd'
        features = contracts(name) + [r for r in rows if not r['category'].endswith('/' + other)]
        data = {'$schema': '../inventory.schema.json', 'suite': name, 'sources': sources(name),
                'features': features, 'excluded': []}
        path.parent.mkdir(exist_ok=True)
        path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n')
    data = json.loads(path.read_text())
    categories = {r['category'] for r in data['features']}
    required = {'ecma2.zip/opc-relationships.xsd'} | {
        key + '/' + KINDS[name][2] for key in ('ecma1.zip', 'ecma4.zip')}
    if (data['suite'] != name or data['sources'] != sources(name) or not required <= categories
            or data['features'][:len(contracts(name))] != contracts(name)):
        raise ValueError(f'{name}: stale inventory, run --refresh')
    return data


def report(name, data, results, inputs, artifacts):
    passed = sum(r['status'] == 'pass' for r in results)
    summary = dict(cases=len(results), passed=passed, failed=len(results) - passed,
                   case_pass_percent=round(100 * passed / len(results), 2) if results else 0,
                   requirement_inventory_complete=False)
    suite = dict(name=name, inventory_version=data['sources'][0]['version'], sources=data['sources'],
                 features=[], results=results, excluded=[], summary=summary)
    formats.site.validation.expand_inventory(suite)
    formats.site.validation.validate_inventory(suite, data)
    measurement = dict(commit=formats.site.git('rev-parse', 'HEAD'), inputs=inputs,
                       generated_at=datetime.now(timezone.utc).isoformat().replace('+00:00', 'Z'),
                       artifacts=artifacts, execution='Native C99 text reader' if results else 'Inventory only')
    return dict(suite=suite, measurement=measurement)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--suites', choices=KINDS, nargs='+', default=list(KINDS))
    parser.add_argument('--output', type=Path)
    parser.add_argument('--inventory-only', action='store_true')
    parser.add_argument('--refresh', action='store_true')
    parser.add_argument('--cache', type=Path)
    args = parser.parse_args()
    if not args.output and not args.refresh:
        parser.error('--output is required unless refreshing')
    rows = list(declarations(args.cache)) if args.refresh else None
    reports = {}
    for name in args.suites:
        path = COVERAGE / name / 'inventory.json'
        data = inventory(name, path, rows)
        print(name, len(data['features']))
        if args.output:
            reports[name] = report(name, data, [], [], {})
    if args.output:
        args.output.write_text(json.dumps(reports, indent=2) + '\n')


if __name__ == '__main__':
    main()
