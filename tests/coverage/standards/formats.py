#!/usr/bin/env python3
"""Independent format fixtures; selected profile inventories are explicit.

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

import compression
import markdown_sections
import office
import spreadsheet
import yaml_cases

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'website/scripts'))
import site_reports as site

HERE = Path(__file__).with_name('formats')
RFC = office.reference('csv')
TSV = office.reference('tsv')
SUITES = ('compression', 'yaml', 'csv', 'tsv', *office.SPREADSHEETS, 'commonmark', 'gfm')
GFM = 'https://github.github.com/gfm/'


# Labels give a reader the relevant rule even when the publisher supplies only
# a section anchor (RFC) or a plain-text registration (IANA).
DELIMITED = {
    'csv': {
        'records': 'CRLF record boundaries · §2 rule 1',
        'final-record': 'Optional final CRLF · §2 rule 2',
        'spaces': 'Spaces are significant · §2 rule 4',
        'empty-fields': 'Empty unquoted fields · ABNF non-escaped',
        'quoted-comma': 'Quoted comma · §2 rule 6',
        'quoted-crlf': 'Quoted CRLF · §2 rule 6',
        'doubled-quote': 'Doubled quote · §2 rule 7',
        'quoted-cr': 'Quoted CR · ABNF escaped',
        'quoted-lf': 'Quoted LF · ABNF escaped',
        'unclosed-quote': 'Reject missing closing quote · ABNF escaped',
        'quote-in-bare-field': 'Reject quote in unquoted field · §2 rule 5',
        'text-after-quote': 'Reject text after closing quote · ABNF field',
        'bare-lf': 'Reject lone LF between records · §2 rule 1',
        'bare-cr': 'Reject lone CR between records · §2 rule 1',
        'unequal-fields': 'Validate record width · §2 rule 4',
        'tab-textdata': 'Reject tab · ABNF TEXTDATA',
        'non-ascii-abnf': 'Reject non-ASCII input · ABNF TEXTDATA',
        'parse-empty-field': 'Quoted empty field · ABNF escaped',
        'parse-empty-records': 'Two empty records · ABNF file',
        'generate-crlf': 'CRLF between records · §2 rule 1',
        'generate-escaping': 'Quote commas and escape quotes · §2 rules 6–7',
        'generate-empty-field': 'Encode an empty field · ABNF escaped',
        'generate-empty-records': 'Encode two empty records · ABNF file',
        'generate-quoted-crlf': 'Quote a field containing CRLF · §2 rule 6',
        'reject-ragged-output': 'Validate output width · §2 rule 4',
        'reject-tab-output': 'Reject tab in output · ABNF TEXTDATA',
        'reject-unicode-output': 'Reject non-ASCII output · ABNF TEXTDATA',
    },
    'tsv': {
        'header-and-records': 'Name line followed by records · BNF tsv',
        'spaces-in-fields': 'Spaces in names and values · BNF name and field',
        'literal-quotes': 'Literal quotes · BNF field',
        'doubled-quotes-are-literal': 'Two literal quotes · BNF field',
        'quoted-tab-is-not-escape': 'Tab inside quotes separates fields · BNF record',
        'unequal-field-count': 'Validate constant tab count · record width',
        'empty-field-outside-bnf': 'Reject empty fields · BNF field',
        'generate-record-lines': 'Terminate every line · BNF nameline and record',
        'generate-literal-quotes': 'Write quotes literally · BNF field',
    },
}


def delimited_declarations(name):
    # Independent examples for the declarations extracted by refresh_formats.
    # Each media comparison varies a single parameter on the same decoded text.
    rows = []

    def add(category, label, operation, value, expected):
        rows.append(dict(id=f'{category}/{label}', category=category, name=label,
                         operation=operation, input=value, expected=expected))

    def grammar(label, text, expected='reject'):
        add('Grammar', label, 'parse', text, expected)

    if name == 'csv':
        grammar('file', 'id,city\r\n1,Lima\r\n2,Rome\r\n',
                [['id', 'city'], ['1', 'Lima'], ['2', 'Rome']])
        grammar('header', 'a,b,c\r\n1,2')
        grammar('record', 'single\r\nnext', [['single'], ['next']])
        grammar('name', '"last, first",id\r\nDoe,7', [['last, first', 'id'], ['Doe', '7']])
        grammar('field', ',plain,"",', [['', 'plain', '', '']])
        grammar('escaped', '"x,""y""\r\nz"', [['x,"y"\r\nz']])
        grammar('non-escaped', 'start"middle"end,1')
        grammar('COMMA', 'a;b,c|d', [['a;b', 'c|d']])
        grammar('CR', '"\r",r', [['\r', 'r']])
        grammar('DQUOTE', '""""', [['"']])
        grammar('LF', 'l,"\n"', [['l', '\n']])
        grammar('CRLF', 'a\r\nb\n')
        printable = ''.join(chr(i) for i in range(32, 127) if i not in (34, 44))
        grammar('TEXTDATA', printable, [[printable]])
        rules = [
            ('format', [['one'], ['two'], ['three']], 'one\r\ntwo\r\nthree'),
            ('parse', 'red\r\nblue', [['red'], ['blue']]),
            ('parse', '"a",b\r\n1,2', [['a', 'b'], ['1', '2']]),
            ('parse', ' x , y \r\n z , w ', [[' x ', ' y '], [' z ', ' w ']]),
            ('parse', 'bare,"quoted",bare', [['bare', 'quoted', 'bare']]),
            ('format', [['1,2', 'a\r\nb', '"']], '"1,2","a\r\nb",""""'),
            ('parse', '"He said ""hi""."', [['He said "hi".']]),
        ]
        for number, (operation, value, expected) in enumerate(rules, 1):
            add('Record rules', f'RFC 4180 §2.{number}', operation, value, expected)
        text = 'city\r\nAsunción'
        add('Media type', 'charset', 'media', [[text, c, 'present'] for c in ('UTF-8', 'US-ASCII')],
            [dict(header=['city'], records=[['Asunción']]), 'reject'])
        text = 'id,name\r\n1,Jo'
        add('Media type', 'header', 'media', [[text, 'us-ascii', h] for h in ('present', 'absent', 'unknown')],
            [dict(header=['id', 'name'], records=[['1', 'Jo']]),
             dict(header=[], records=[['id', 'name'], ['1', 'Jo']]), 'reject'])
    else:
        grammar('field', 'A\tB\nleft\t\n')
        grammar('name', 'A\t\n1\t2\n')
        grammar('nameline', 'First\tSecond\tThird\r\na\tb\tc\r\n',
                [['First', 'Second', 'Third'], ['a', 'b', 'c']])
        grammar('record', 'A\tB\n1\t2\n3\t4')
        grammar('tsv', 'A\tB\n')
        text = 'Name\tCity\nZoë\t東京\n'
        parsed = [['Name', 'City'], ['Zoë', '東京']]
        add('Media type', 'Character Set', 'media', [[text, c, '8bit'] for c in ('utf-8', 'us-ascii', '')],
            [parsed, 'reject', 'reject'])
        add('Media type', 'Encoding Type', 'media', [[text, 'UTF-8', e] for e in ('8BIT', '7bit', '')] +
            [['A\tB\n1\t2\n', 'UTF-8', '7bit']], [parsed, 'reject', 'reject', [['A', 'B'], ['1', '2']]])
    return rows


def fixtures(name):
    if name == 'yaml':
        return json.loads(yaml_cases.DATA.read_text())
    if name == 'compression':
        return compression.fixtures()
    if name in office.SPREADSHEETS:
        return office.inventory(name)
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
        rows = [r for r in rows if r['id'] not in api_cases]
    else:
        rows = json.loads((HERE / f'{name}.json').read_text())
    for row in rows:
        row['category'] = 'Export' if row['operation'].startswith('format') else 'Import'
        row['name'] = DELIMITED[name][row['id']]
    rows.sort(key=lambda row: row['category'] == 'Export')
    return rows + delimited_declarations(name)


def execute(name, rows, scratch, tools, markdown_backends=False):
    delimiter = ',' if name == 'csv' else '\t'
    markdown = name in {'commonmark', 'gfm'}
    entry = ROOT / ('modules/text/markdown_format.c' if markdown else 'modules/csv/csv.ts')
    exports = ('parseDocument, renderHtml' if markdown else
               'parseRfc4180, formatRfc4180, parseCsvMedia' if name == 'csv' else
               'parseTsv, formatTsv, parseTsvMedia' if name == 'tsv' else 'parse, format')
    if name == 'yaml':
        entry, exports = ROOT / 'modules/pyyaml/yaml.c', 'safe_load'
    lines = [f'import {{ {exports} }} from {json.dumps(str(entry))};']
    for r in rows:
        if name == 'yaml':
            lines.append(f'try {{ print(JSON.stringify({{value: safe_load({json.dumps(r["input"], ensure_ascii=False)})}})); }} '
                         'catch (error: any) { print(JSON.stringify({error: error.kind})); }')
            continue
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
        if r.get('operation') == 'media':
            function = 'parseCsvMedia' if name == 'csv' else 'parseTsvMedia'
            if name == 'csv':
                rejection = 'error === "Invalid CSV media parameters" || ' + rejection
            lines.append('{ const observations: any[] = [];')
            for args in r['input']:
                arguments = ', '.join(map(json.dumps, args))
                lines.append(f'try {{ observations.push({function}({arguments})); }} '
                             f'catch (error: any) {{ observations.push({rejection}); }}')
            lines.append('print(JSON.stringify(observations)); }')
            continue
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
    if name == 'yaml':
        # Python equality treats True and 1 as equal. Compare typed JSON trees.
        for row, value, result in zip(rows, actual, results):
            passed = yaml_cases.matches(value, row['expected'])
            result['status'] = result['backends']['typescript/zx'] = 'pass' if passed else 'fail'
    if name in DELIMITED or markdown or name == 'yaml':
        for row, value, result in zip(rows, actual, results):
            if markdown and row.get('category') != 'Specification sections':
                continue
            result['detail'] = (f'Input {json.dumps(row["input"], ensure_ascii=False)}\n'
                                f'Expected {json.dumps(row["expected"], ensure_ascii=False)}\n'
                                f'Observed {json.dumps(value, ensure_ascii=False)}')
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


def report(name, rows, results, *, expand=True):
    reference = office.reference(name) if name in office.OFFICE else {
        'yaml': yaml_cases.REFERENCE, 'compression': compression.SOURCES[0]['url'], 'commonmark': 'https://spec.commonmark.org/0.31.2/', 'gfm': GFM}[name]
    states = {r['feature']: r['status'] for r in results}
    if len(states) != len(results) or not states.keys() <= {r['id'] for r in rows}:
        raise ValueError(f'{name}: duplicate or unknown observation')
    features = [dict(id=r['id'], name=r.get('name', r['id']), category=r['category'], url=r.get('url', reference),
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
    if expand:
        paths += [HERE.parent.parent / name / 'inventory.json', HERE.parent / 'refresh_formats.py']
    if name in office.OFFICE:
        paths += [office.PINS, Path(office.__file__)]
    if name in office.SPREADSHEETS:
        paths += spreadsheet.inputs(name)
    elif name == 'yaml':
        paths += [Path(yaml_cases.__file__), yaml_cases.DATA, ROOT / 'modules/pyyaml/yaml.c',
                  ROOT / 'modules/pyyaml/zx-package.json', *(ROOT / 'modules/python' / f'py_{part}.h' for part in ('common', 'args', 'values', 'numeric'))]
    elif name == 'compression':
        paths += [Path(compression.__file__), *(compression.ZIP / f for f in compression.FILES)]
    else:
        if name in {'tsv', 'gfm'}:
            paths += [HERE / f'{name}.json']
        module = ROOT / 'modules' / ('csv' if name in {'csv', 'tsv'} else 'text')
        paths += [p for p in module.iterdir() if p.is_file() and p.suffix in {'.c', '.h', '.ts', '.json'}]
    if name != 'compression':
        paths += [ROOT / 'src/compiler/frontends/c99/include/ziran_value.h']
    if name in {'csv', 'tsv'}:
        paths += [ROOT / 'modules/text/rope.h']
    if name == 'commonmark':
        paths += [HERE.parent.parent / 'marked/commonmark.json', HERE.parent.parent / 'marked/inventory.json']
    if name in {'commonmark', 'gfm'}:
        paths = [p for p in paths if not (p.parent == module and p.name.startswith('html')) and p.name != 'zx-package.json']
        paths.append(Path(markdown_sections.__file__))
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
    version = {'yaml': yaml_cases.VERSION, 'compression': compression.VERSION, 'commonmark': 'CommonMark 0.31.2 examples',
               'gfm': 'GFM 0.29-gfm (2019-04-06), all 677 published examples',
               'csv': 'RFC 4180 §2', 'tsv': 'IANA TSV registration',
               'gnumeric': 'Gnumeric 1.12.57 · XML v10', 'ods': 'OpenDocument 1.2',
               'xlsx': 'ECMA-376 · 5th edition'}[name]
    inventory = 'office.py' if name in office.SPREADSHEETS else 'formats.py'
    if name == 'compression':
        inventory = 'compression.py'
    if name == 'yaml':
        inventory = 'yaml_cases.py'
    # The pinned corpus digest covers only official numbered examples.
    corpus = [r for r in rows if r['id'].startswith('example-')] if name in {'commonmark', 'gfm'} else rows
    if name in office.SPREADSHEETS:
        # The fixture digest identifies the authored import and export checks.
        # The schema declarations have separate pinned upstream sources.
        corpus = office.inventory(name)
    source = dict(name=('Complete pinned official example corpus (canonical JSON digest)' if name in {'commonmark', 'gfm'} else
                        'Selected fixture inventory (canonical JSON digest)'), version=version,
                  url=f'https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/standards/{inventory}', definitions=reference,
                  sha256=hashlib.sha256(json.dumps(corpus, sort_keys=True).encode()).hexdigest(),
                  license='See referenced specification and repository licenses')
    suite = dict(name=name, inventory_version=source['version'], sources=[source],
                 excluded=([dict(name='API conventions', url=RFC, count=4, reason='Empty input as zero records, zero-field array rejection and roundtrip identity are API choices; no RFC 4180 credit.')] if name == 'csv' else
                           [dict(name='Quoted tab-delimited dialect', url=TSV, count=6, reason='Preserved in formats/tsv-dialect.json; not IANA TSV conformance.')] if name == 'tsv' else []), features=features, results=results, categories=categories,
                 summary=dict(features=len(rows), tested_features=len(results),
                              untested_features=len(rows)-len(results),
                              tested_feature_percent=round(100*len(results)/len(rows), 2),
                              cases=len(results), passed=passed, failed=len(results)-passed,
                              case_pass_percent=round(100*passed/len(results), 2) if results else 0,
                              inventory_complete=False,
                              backends=backends))
    if name == 'yaml':
        suite['summary']['requirement_inventory_complete'] = False
    if name == 'compression':
        suite['sources'] += compression.SOURCES
        suite['summary'].update(inventory_complete=passed == len(rows), requirement_inventory_complete=False)
    if name in office.OFFICE:
        suite['sources'] = [office.SOURCES[key] for key in office.OFFICE[name]] + [source]
        suite['summary']['requirement_inventory_complete'] = False
    if name == 'commonmark':
        upstream = json.loads((HERE.parent.parent / 'marked/inventory.json').read_text())
        suite['sources'] += [item for item in upstream['sources'] if item['url'] == 'https://spec.commonmark.org/0.31.2/spec.json']
    if name in {'commonmark', 'gfm'}:
        if expand and name == 'commonmark':
            inventory = json.loads((HERE.parent.parent / name / 'inventory.json').read_text())
            suite['sources'] += [item for item in inventory['sources'] if item['url'] == reference]
        suite['summary']['section_protocol'] = (
            'One authored HTML comparison per heading. Introductory and algorithm sections sample observable '
            'behavior only. These checks do not establish full prose conformance or internal parsing strategy.')
        suite['summary']['example_corpus_complete'] = True
        suite['summary']['requirement_inventory_complete'] = False
        suite['summary']['example_protocol'] = 'CommonMark 0.31.2 official HTML' if name == 'commonmark' else 'GFM 0.29-gfm published HTML with explicit upstream example extension flags'
        if name == 'gfm':
            pins = json.loads((HERE / 'markdown-pins.json').read_text())
            suite['sources'] += [dict(name='Published GFM specification', version='0.29-gfm (2019-04-06)',
                                      url=GFM, sha256=pins['files'][0]['sha256'], license='CC-BY-SA-4.0')]
    measured = dict(commit=site.git('rev-parse', 'HEAD'), inputs=inputs,
                    generated_at=datetime.now(timezone.utc).isoformat().replace('+00:00', 'Z'))
    if name in DELIMITED:
        for n, item in enumerate(suite['excluded']):
            item.update(id=f'dialect/{n}', category='Outside standard')
    if expand:
        site.validation.expand_inventory(suite)
    return suite, measured


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory-only', action='store_true')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--site', action='store_true')
    parser.add_argument('--markdown-backends', action='store_true', help='Also execute Markdown on native, portable JS and Chromium')
    parser.add_argument('--suites', nargs='+', choices=SUITES, default=SUITES)
    args = parser.parse_args()
    if args.site and args.inventory_only:
        parser.error('Inventory-only runs cannot replace published measurements')
    if args.output.resolve().is_relative_to(ROOT):
        parser.error('--output must be outside the checkout')
    reports = {}
    with tempfile.TemporaryDirectory(prefix='ziran-formats-') as directory:
        scratch = Path(directory)
        tools = {}
        if not args.inventory_only and set(args.suites) != {'compression'}:
            subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run'], cwd=ROOT, check=True)
            for key, filename in [('compiler', 'ziran-compile'), ('runner', 'ziran-run')]:
                tools[key] = scratch / filename
                shutil.copy2(ROOT / 'build' / filename, tools[key])
        for name in args.suites:
            rows = fixtures(name)
            # Refresh and the uniform GFM differential consume only the published corpus.
            if name in {'commonmark', 'gfm'}:
                rows.extend(markdown_sections.sections(name, rows))
            if name in ('ods', 'xlsx'):
                rows.extend(spreadsheet.schema_rows(name))
            before = report(name, rows, [])[1]['inputs']
            results, artifacts = [], {}
            execution = 'Inventory only. No behavior executed.'
            if not args.inventory_only:
                if name == 'compression':
                    results, artifacts, execution = compression.execute(rows, scratch)
                elif name in office.SPREADSHEETS:
                    results, artifacts = spreadsheet.execute(name, rows, scratch, tools)
                    execution = 'TypeScript client on the C ZX interpreter with the Linux libspreadsheet 1.12.57 provider.'
                    if name == 'gnumeric':
                        execution += ' Native C99 fragment checks compare valid and invalid XML with XMLSchema.'
                    if name in ('ods', 'xlsx'):
                        execution += (' Portable C99 workbook imports run on ZX. Native C99 regression checks compare '
                                      'the workbook model with a field present, omitted and in an unrelated namespace. '
                                      'Separate C99 placement checks compare valid and invalid XML against ')
                        execution += ('Relax NG in ODS packages and isolated grammar fragments.' if name == 'ods' else
                                      'Strict, Transitional and OPC XMLSchema examples in isolated XLSX parts and fragments.')
                else:
                    results = execute(name, rows, scratch, tools, args.markdown_backends)
                    artifacts = {key: hashlib.sha256(value.read_bytes()).hexdigest() for key, value in tools.items()}
                    execution = 'TypeScript language / frozen C ZX interpreter'
            suite, measured = report(name, rows, results)
            # A concurrent commit can update provenance without changing the
            # bytes compiled. Guard source content, retaining final provenance.
            if [(p['path'], p['sha256']) for p in before] != [(p['path'], p['sha256']) for p in measured['inputs']]:
                raise ValueError(f'{name}: source inputs changed during execution; rerun')
            measured.update(artifacts=artifacts, execution=execution)
            if results and name in {'commonmark', 'gfm'} and args.markdown_backends:
                backend = json.loads((scratch / f'{name}-paths.json').read_text())
                measured['execution'] = 'TypeScript language / shared C99 bodies compiled to ZX; C interpreter, emitted native, portable JavaScript and Chromium'
                measured['browser_version'] = backend['browserVersion']
                measured['backend_artifacts'] = backend['artifacts']
            reports[name] = dict(suite=suite, measurement=measured)
            if args.site:
                site.write_suite(name, suite, measured)
            print(name, suite['summary'])
    args.output.write_text(json.dumps(reports, indent=2) + '\n')


if __name__ == '__main__':
    main()
