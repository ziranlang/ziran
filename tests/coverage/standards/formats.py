#!/usr/bin/env python3
"""Independent format fixtures; selected dialect/path inventories are explicit.

Run with --output outside the checkout. --inventory-only never executes a parser.
The saved reports use the same searchable matrix as the existing API suites.
"""
import argparse
from collections import Counter
import csv
from datetime import datetime, timezone
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'scripts'))
import site_coverage as site

HERE = Path(__file__).with_name('formats')
RFC = 'https://www.rfc-editor.org/rfc/rfc4180.html#section-2'
TSV = 'https://www.iana.org/assignments/media-types/text/tab-separated-values'
GFM = 'https://github.github.com/gfm/'


def fixtures(name):
    if name in {'commonmark', 'gfm'}:
        from markdown_fixtures import verify_pins
        verify_pins()
        path = HERE.parent.parent / 'marked/commonmark.json' if name == 'commonmark' else HERE / 'gfm.json'
        return [dict(id=f'example-{r["example"]}', category=r['section'],
                     input=r['markdown'], expected=r['html'],
                     options=dict(gfm=name == 'gfm',
                                  autolinks='autolink' in r.get('extensions', []),
                                  tagfilter='tagfilter' in r.get('extensions', [])))
                for r in json.loads(path.read_text())]
    if name == 'csv':
        entries = [('records', 'a,b\r\nc,d\r\n'), ('final-record', 'a,b'),
                   ('spaces', ' a , b '), ('empty-fields', 'a,,\r\n'),
                   ('quoted-comma', '"a,b",c'), ('quoted-crlf', '"a\r\nb",c'),
                   ('doubled-quote', '"a""b",c'),
                   ('quoted-cr', '"a\rb",c'), ('quoted-lf', '"a\nb",c')]
        rows = [dict(id=i, operation='parse', input=text,
                     expected=list(csv.reader(io.StringIO(text, newline=''), strict=True)))
                for i, text in entries]
        rows += [dict(id=i, operation='reject', input=text, expected='reject')
                 for i, text in [('unclosed-quote', '"abc'),
                                 ('quote-in-bare-field', 'a"b'),
                                 ('text-after-quote', '"a"b'),
                                 ('bare-lf', 'a,b\nc,d'),
                                 ('bare-cr', 'a,b\rc,d'),
                                 ('unequal-fields', 'a,b\r\nc'),
                                 ('tab-textdata', 'a\tb,c'),
                                 ('non-ascii-abnf', 'é,b')]]
        rows += [dict(id='generate-crlf', operation='format',
                      input=[['a', 'b'], ['c', 'd']], expected='a,b\r\nc,d'),
                 dict(id='generate-escaping', operation='format',
                      input=[['a,b', 'a"b']], expected='"a,b","a""b"')]
        rows += [dict(id=i, operation='parse', input=text, expected=value) for i, text, value in [
            ('parse-no-records', '', []), ('parse-empty-field', '""', [['']]),
            ('parse-empty-records', '""\r\n""', [[''], ['']])]]
        rows += [dict(id=i, operation='format', input=value, expected=text) for i, value, text in [
            ('generate-no-records', [], ''), ('generate-empty-field', [['']], '""'),
            ('generate-empty-records', [[''], ['']], '""\r\n""'),
            ('generate-quoted-crlf', [['a\r\nb', 'c']], '"a\r\nb",c')]]
        rows += [dict(id=i, operation='format-reject', input=value, expected='reject') for i, value in [
            ('reject-ragged-output', [['a', 'b'], ['c']]),
            ('reject-zero-fields', [[]]), ('reject-tab-output', [['a\tb']]),
            ('reject-unicode-output', [['é']])]]
        rows.append(dict(id='empty-field-roundtrip', operation='roundtrip', input=[['']], expected=[['']]))
        api_cases = {'parse-no-records', 'generate-no-records', 'reject-zero-fields', 'empty-field-roundtrip'}
        return [dict(category='RFC 4180 selected constraints', **r) for r in rows if r['id'] not in api_cases]
    return json.loads((HERE / f'{name}.json').read_text())


def execute(name, rows, scratch, tools, markdown_backends=False):
    if name == 'workbook':
        raise ValueError('Use workbook.py for native workbook measurements')
    delimiter = ',' if name == 'csv' else '\t'
    markdown = name in {'commonmark', 'gfm'}
    entry = ROOT / ('modules/text/markdown_format.c' if markdown else 'modules/csv/csv.ts')
    exports = ('parseDocument, renderHtml' if markdown else
               'parseRfc4180, formatRfc4180' if name == 'csv' else
               'parseTsv, formatTsv' if name == 'tsv' else 'parse, format')
    lines = [f'import {{ {exports} }} from {json.dumps(str(entry))};']
    for r in rows:
        operation = 'format' if r.get('operation', '').startswith('format') else 'parse'
        call = (f'renderHtml(parseDocument({json.dumps(r["input"])}, {json.dumps(r["options"])}))' if markdown else
                f'{operation}Rfc4180({json.dumps(r["input"])})' if name == 'csv' else
                f'{operation}Tsv(({json.dumps(r["input"])}) as any)' if name == 'tsv' else
                f'{operation}({json.dumps(r["input"])}, {json.dumps(delimiter)})')
        if r.get('operation') == 'roundtrip':
            call = f'parseRfc4180(formatRfc4180({json.dumps(r["input"])}))'
        rejection = ('error === "Invalid RFC 4180 CSV" || error === "csv.formatRfc4180 requires equal nonempty rows" ? "reject" : error'
                     if name == 'csv' else 'error === "Invalid IANA TSV" ? "reject" : error' if name == 'tsv' else
                     '{error: String(error), message: error && error.message}')
        lines.append(f'try {{ print(JSON.stringify({call})); }} catch (error: any) {{ print(JSON.stringify({rejection})); }}')
    source = scratch / f'{name}.ts'
    image = scratch / f'{name}.zx'
    source.write_text('\n'.join(lines) + '\n')
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    subprocess.run([str(tools['compiler']), 'source', str(source), '-o', str(image)], cwd=ROOT, env=env, check=True, timeout=180)
    completed = subprocess.run([str(tools['runner']), str(image)], cwd=ROOT, env=env,
                               check=True, text=True, capture_output=True, timeout=180)
    # JSON strings may contain Unicode line separators; only the printer's LF
    # delimits observations.
    actual = [json.loads(line) for line in completed.stdout.rstrip('\n').split('\n')]
    if len(actual) != len(rows):
        raise ValueError(f'{name}: expected {len(rows)} observations, got {len(actual)}')
    results = [dict(id=r['id'], feature=r['id'], status='pass' if value == r['expected'] else 'fail',
                 backends={'typescript/zx': 'pass' if value == r['expected'] else 'fail'},
                 **({} if value == r['expected'] else {'detail': f'Expected {r["expected"]!r}; observed {value!r}'}))
            for r, value in zip(rows, actual)]
    if markdown and markdown_backends:
        output = scratch / f'{name}-paths.json'
        subprocess.run(['node', '--experimental-transform-types', str(Path(__file__).with_name('markdown_paths.ts')),
                        str(image), str(output), str(tools['compiler'])], cwd=ROOT, env=env, check=True, timeout=1200)
        observations = json.loads(output.read_text())
        for backend in ('native', 'portable', 'browser'):
            values = [json.loads(line) for line in observations[backend].rstrip('\n').split('\n')]
            if len(values) != len(rows):
                raise ValueError(f'{name}/{backend}: missing observations')
            for r, value, result in zip(rows, values, results):
                passed = value == r['expected']
                result['backends'][f'typescript/{backend}'] = 'pass' if passed else 'fail'
                if not passed:
                    result['status'] = 'fail'
                    result['detail'] = result.get('detail', '') + f'\n{backend}: expected {r["expected"]!r}; observed {value!r}'
    return results


def report(name, rows, results):
    reference = {'csv': RFC, 'tsv': TSV,
                 'commonmark': 'https://spec.commonmark.org/0.31.2/', 'gfm': GFM,
                 'workbook': 'https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/standards/workbook.py'}[name]
    states = {r['feature']: r['status'] for r in results}
    features = [dict(id=r['id'], name=r['id'], category=r['category'], url=reference,
                     status=states.get(r['id'], 'untested'),
                     cases=[r['id']] if r['id'] in states else []) for r in rows]
    categories = {}
    for category in dict.fromkeys(r['category'] for r in rows):
        counts = Counter(f['status'] for f in features if f['category'] == category)
        total = sum(counts.values())
        tested = counts['pass'] + counts['fail']
        categories[category] = dict(total=total, tested=tested, passing=counts['pass'],
                                    failing=counts['fail'], untested=counts['untested'],
                                    tested_percent=round(100 * tested / total, 2))
    passed = sum(r['status'] == 'pass' for r in results)
    backends = {key: dict(passed=sum(r.get('backends', {}).get(key) == 'pass' for r in results),
                          failed=sum(r.get('backends', {}).get(key) == 'fail' for r in results))
                for key in dict.fromkeys(key for r in results for key in r.get('backends', {}))}
    paths = [Path(__file__)]
    if name != 'csv' and name != 'commonmark':
        paths += [HERE / f'{name}.json']
    module = ROOT / 'modules' / ('csv' if name in {'csv', 'tsv'} else 'text' if name in {'gfm', 'commonmark'} else 'gnumeric')
    paths += [p for p in module.iterdir() if p.is_file() and p.suffix in {'.c', '.h', '.ts', '.json'}]
    paths += [ROOT / 'src/compiler/c99/include/ziran_value.h']
    if name in {'csv', 'tsv'}:
        paths += [ROOT / 'modules/text/rope.h']
    if name == 'commonmark':
        paths += [HERE.parent.parent / 'marked/commonmark.json', HERE.parent.parent / 'marked/inventory.json']
    if name in {'commonmark', 'gfm'}:
        paths = [p for p in paths if not (p.parent == module and p.name.startswith('html')) and p.name != 'zx-package.json']
        paths += [HERE / 'markdown-pins.json', Path(__file__).with_name('markdown_fixtures.py'), Path(__file__).with_name('markdown_paths.ts')]
        paths += list((HERE / 'upstream').iterdir())
    tracked = set(site.git('ls-files').splitlines())
    modified = set(site.git('diff', 'HEAD', '--name-only').splitlines())
    inputs = []
    modules = {}
    for p in sorted(set(paths)):
        relative = p.relative_to(ROOT)
        local = str(relative)
        changes, registered = modified, tracked
        metadata = None
        if relative.parts[0] == 'modules':
            folder = ROOT / Path(*relative.parts[:2])
            if folder not in modules:
                def git(*args):
                    return subprocess.check_output(['git', '-C', str(folder), *args], text=True).strip()
                modules[folder] = dict(changes=set(git('diff', 'HEAD', '--name-only').splitlines()),
                                       tracked=set(git('ls-files').splitlines()),
                                       commit=git('rev-parse', 'HEAD'),
                                       origin=git('remote', 'get-url', 'origin').removesuffix('.git'))
            metadata = modules[folder]
            local = str(Path(*relative.parts[2:]))
            changes, registered = metadata['changes'], metadata['tracked']
        item = dict(path=str(relative), sha256=hashlib.sha256(p.read_bytes()).hexdigest(),
                    modified=local in changes or local not in registered, tracked=local in registered)
        if metadata and not item['modified'] and metadata['origin'].startswith('https://git.waozi.xyz/'):
            item['source_url'] = f'{metadata["origin"]}/src/commit/{metadata["commit"]}/{local}'
        inputs.append(item)
    version = {'commonmark': 'CommonMark 0.31.2 examples',
               'gfm': 'GFM 0.29-gfm (2019-04-06), all 677 published examples'}.get(name, site.SUITES[name][1])
    source = dict(name=('Complete pinned official example corpus (canonical JSON digest)' if name in {'commonmark', 'gfm'} else
                        'Selected fixture inventory (canonical JSON digest)'), version=version,
                  url='https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/standards/formats.py', definitions=reference,
                  sha256=hashlib.sha256(json.dumps(rows, sort_keys=True).encode()).hexdigest(),
                  license='See referenced specification and repository licenses')
    suite = dict(name=name, inventory_version=source['version'], sources=[source],
                 excluded=([dict(name='API conventions', url=RFC, count=4, reason='Empty input as zero records, zero-field array rejection and roundtrip identity are API choices; no RFC 4180 credit.')] if name == 'csv' else
                           [dict(name='Quoted tab-delimited dialect', url=TSV, count=6, reason='Preserved in formats/tsv-dialect.json; not IANA TSV conformance.')] if name == 'tsv' else
                           [dict(name='Format standard conformance', url=reference, reason='Seven native implementation paths with four values each; no ODF, OOXML, CSV or Gnumeric specification coverage established.')] if name == 'workbook' else []), features=features, results=results, categories=categories,
                 summary=dict(features=len(rows), tested_features=len(results),
                              untested_features=len(rows)-len(results),
                              tested_feature_percent=round(100*len(results)/len(rows), 2),
                              cases=len(results), passed=passed, failed=len(results)-passed,
                              case_pass_percent=round(100*passed/len(results), 2) if results else 0,
                              inventory_complete=False,
                              backends=backends))
    if name == 'commonmark':
        upstream = json.loads((HERE.parent.parent / 'marked/inventory.json').read_text())
        suite['sources'] += [item for item in upstream['sources'] if item['url'] == 'https://spec.commonmark.org/0.31.2/spec.json']
    if name in {'commonmark', 'gfm'}:
        suite['summary']['example_corpus_complete'] = True
        suite['summary']['requirement_inventory_complete'] = False
        suite['summary']['example_protocol'] = 'CommonMark 0.31.2 official HTML' if name == 'commonmark' else 'GFM 0.29-gfm published HTML with explicit upstream example extension flags'
        if name == 'gfm':
            pins = json.loads((HERE / 'markdown-pins.json').read_text())
            suite['sources'] += [dict(name='Published GFM specification', version='0.29-gfm (2019-04-06)',
                                      url=GFM, sha256=pins['files'][0]['sha256'], license='CC-BY-SA-4.0')]
    measured = dict(commit=site.git('rev-parse', 'HEAD'), inputs=inputs,
                    generated_at=datetime.now(timezone.utc).isoformat().replace('+00:00', 'Z'))
    return suite, measured


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory-only', action='store_true')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--site', action='store_true')
    parser.add_argument('--markdown-backends', action='store_true', help='Also execute Markdown on native, portable JS and Chromium')
    parser.add_argument('--suites', nargs='+', choices=('csv', 'tsv', 'commonmark', 'gfm', 'workbook'),
                        default=['csv', 'tsv', 'commonmark', 'gfm'])
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(ROOT):
        parser.error('--output must be outside the checkout')
    if 'workbook' in args.suites and not args.inventory_only:
        parser.error('Use workbook.py for native workbook measurements; workbook inventory requires --inventory-only')
    reports = {}
    with tempfile.TemporaryDirectory(prefix='ziran-formats-') as directory:
        scratch = Path(directory)
        tools = {}
        if not args.inventory_only:
            subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run'], cwd=ROOT, check=True)
            for key, filename in [('compiler', 'ziran-compile'), ('runner', 'ziran-run')]:
                tools[key] = scratch / filename
                shutil.copy2(ROOT / 'build' / filename, tools[key])
        for name in args.suites:
            rows = fixtures(name)
            before = report(name, rows, [])[1]['inputs']
            results = [] if args.inventory_only else execute(name, rows, scratch, tools, args.markdown_backends)
            suite, measured = report(name, rows, results)
            # A concurrent commit can update provenance without changing the
            # bytes compiled. Guard source content, retaining final provenance.
            if [(p['path'], p['sha256']) for p in before] != [(p['path'], p['sha256']) for p in measured['inputs']]:
                raise ValueError(f'{name}: source inputs changed during execution; rerun')
            measured['artifacts'] = {key: hashlib.sha256(value.read_bytes()).hexdigest() for key, value in tools.items()} if results else {}
            measured['execution'] = 'TypeScript frontend / frozen C ZX interpreter' if results else 'Inventory only; no behavior executed'
            if results and name in {'commonmark', 'gfm'} and args.markdown_backends:
                backend = json.loads((scratch / f'{name}-paths.json').read_text())
                measured['execution'] = 'TypeScript frontend / shared C99 bodies compiled to ZX; C interpreter, emitted native, portable JavaScript and Chromium'
                measured['browser_version'] = backend['browserVersion']
                measured['backend_artifacts'] = backend['artifacts']
            reports[name] = dict(suite=suite, measurement=measured)
            if args.site:
                site.write_suite(name, suite, measured)
            print(name, suite['summary'])
    args.output.write_text(json.dumps(reports, indent=2) + '\n')


if __name__ == '__main__':
    main()
