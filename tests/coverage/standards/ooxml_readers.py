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


# Hand-authored inputs and expectations, independent of the reader and its ZIP code.
PACKAGE = 'http://schemas.openxmlformats.org/package/2006/'
TRANS = 'http://schemas.openxmlformats.org/'
STRICT = 'http://purl.oclc.org/ooxml/'


def sample(name, key):
    word = name == 'docx'
    prefix = 'x' if word else 'd'

    def run(text):
        space = ' xml:space="preserve"' if word else ''
        return f'<{prefix}:r><{prefix}:t{space}>{text}</{prefix}:t></{prefix}:r>'

    def paragraph(text):
        return f'<{prefix}:p>{text}</{prefix}:p>'

    def shape(text):
        return f'<s:sp><s:txBody><d:bodyPr/>{text}</s:txBody></s:sp>'

    body, expected = paragraph(run('one')), 'one'
    if key == 'text':
        body, expected = paragraph(run('Café &amp; &#x1F600; &lt;x&gt;')), 'Café & 😀 <x>'
    elif key == 'runs':
        body, expected = paragraph(run(' left ') + run(' right ')), ' left  right '
    elif key == 'paragraphs':
        body, expected = body + paragraph('') + paragraph(run('end')), 'one\n\nend'
    elif key in ('break', 'tab'):
        control = '<x:r><x:tab/></x:r>' if key == 'tab' else ('<x:r><x:br/></x:r>' if word else '<d:br/>')
        body = paragraph(run('a') + control + run('b'))
        expected = 'a\tb' if key == 'tab' else 'a\nb'
    elif key == 'deleted':
        body = paragraph('<x:del><x:r><x:delText>old</x:delText></x:r></x:del>' + run('one'))
    elif key == 'link':
        body = paragraph('<x:hyperlink x:anchor="local">' + run('one') + '</x:hyperlink>')
    elif key == 'table':
        cells = ''.join('<x:tc>' + paragraph(run(t)) + '</x:tc>' for t in ('A', 'B'))
        body, expected = f'<x:tbl><x:tr>{cells}</x:tr></x:tbl>', 'A\nB'
    elif key == 'shapes':
        return shape(body) + shape(paragraph(run('two'))), 'one\ntwo'
    elif key == 'order':
        expected = 'second\fone'
    elif key in ('external', 'missing', 'malformed', 'foreign', 'crc', 'missing-slide', 'external-slide'):
        expected = None
    elif key not in ('strict', 'target'):
        raise ValueError(key)
    return (body if word else shape(body)), expected


# One mutation per OPC declaration, with the referenced part still present.
OPC = {
    'CT_Relationship/attribute:Id': ('Id="main"', 'Id=""', None),
    'CT_Relationship/attribute:Target': ('Target="', 'Target="/', 'one'),
    'CT_Relationship/attribute:TargetMode': ('Id="main"', 'Id="main" TargetMode="Internal"', 'one'),
    'CT_Relationship/attribute:Type': ('/officeDocument"', '/image"', None),
    'element:Relationship': ('<Relationship ', '<Unrelated ', None),
    'element:Relationships': ('Relationships', 'Unrelated', None),
}


def package(name, key, strict):
    body, expected = sample(name, 'strict' if key in OPC else key)
    word = name == 'docx'
    base, year = (STRICT, '/') if strict or key == 'strict' else (TRANS, '/2006/')
    rel = base + 'officeDocument' + year + 'relationships'
    language = 'wordprocessingml' if word else 'presentationml'
    ns = base + language + year + 'main' if key != 'foreign' else 'urn:unrelated'
    main = 'word/document.xml' if word else 'ppt/presentation.xml'
    if key == 'target':
        main = 'alternate/content.xml'
    folder, filename = main.split('/')

    def relationship(rid, kind, target, external):
        mode = ' TargetMode="External"' if external else ''
        return f'<Relationship Id="{rid}" Type="{rel}/{kind}" Target="{target}"{mode}/>'

    def relationships(content):
        return f'<Relationships xmlns="{PACKAGE}relationships">{content}</Relationships>'

    parts = {'_rels/.rels': relationships(relationship('main', 'officeDocument', main, key == 'external'))}
    if key in OPC:
        old, new, expected = OPC[key]
        root = parts['_rels/.rels']
        if old not in root:
            raise ValueError(f'No mutation site for {key}')
        parts['_rels/.rels'] = root.replace(old, new)
    types = {main: language + '.document.main' if word else language + '.presentation.main'}
    if word:
        xml = f'<x:document xmlns:x="{ns}"><x:body>{body}</x:body></x:document>'
    else:
        ids, links = [], []
        for index in range(1, 3 if key == 'order' else 2):
            rid = f'r{index}'
            target = f'slides/custom{index}.xml'
            ids.insert(0, f'<s:sldId id="{255 + index}" r:id="{rid}"/>')
            if key != 'missing-slide':
                links.append(relationship(rid, 'slide', target, key == 'external-slide'))
            content = body if index == 1 else body.replace('one', 'second')
            parts[f'{folder}/{target}'] = (
                f'<s:sld xmlns:s="{ns}" xmlns:d="{base}drawingml{year}main">'
                f'<s:cSld><s:spTree>{content}</s:spTree></s:cSld></s:sld>')
            types[f'{folder}/{target}'] = language + '.slide'
        parts[f'{folder}/_rels/{filename}.rels'] = relationships(''.join(links))
        xml = (f'<s:presentation xmlns:s="{ns}" xmlns:r="{rel}"><s:sldIdLst>'
               + ''.join(ids) + '</s:sldIdLst></s:presentation>')
    if key != 'missing':
        parts[main] = xml[:-1] if key == 'malformed' else xml
    parts['[Content_Types].xml'] = (
        f'<Types xmlns="{PACKAGE}content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        + ''.join(f'<Override PartName="/{path}" ContentType="application/vnd.openxmlformats-officedocument.{kind}+xml"/>'
                  for path, kind in types.items()) + '</Types>')
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, 'w') as archive:
        for path, value in parts.items():
            archive.writestr(zipfile.ZipInfo(path), value.encode(), compress_type=zipfile.ZIP_DEFLATED)
        if key == 'crc':
            crc = archive.getinfo(main).CRC.to_bytes(4, 'little')
    raw = stream.getvalue()
    if key == 'crc':
        # Change both directory and local CRCs while preserving compressed XML.
        if raw.count(crc) != 2:
            raise ValueError('Ambiguous CRC offset')
        raw = raw.replace(crc, bytes([crc[0] ^ 1]) + crc[1:])
    return raw, expected


# Each strict case changes a specific construct relative to the one-run baseline.
STRICT_CASES = {
    'docx': {
        'text': 'wml.xsd/EG_RunInnerContent/element:t',
        'paragraphs': 'wml.xsd/EG_ContentBlockContent/element:p',
        'runs': 'wml.xsd/EG_ContentRunContent/element:r',
        'break': 'wml.xsd/EG_RunInnerContent/element:br',
        'tab': 'wml.xsd/EG_RunInnerContent/element:tab',
        'deleted': 'wml.xsd/EG_RunInnerContent/element:delText',
        'table': 'wml.xsd/EG_ContentCellContent/element:tc',
    },
    'pptx': {
        'text': 'dml-main.xsd/CT_RegularTextRun/element:t',
        'paragraphs': 'dml-main.xsd/CT_TextBody/element:p',
        'runs': 'dml-main.xsd/EG_TextRun/element:r',
        'break': 'dml-main.xsd/EG_TextRun/element:br',
        'shapes': 'pml.xsd/CT_GroupShape/element:sp',
        'order': 'pml.xsd/CT_SlideIdList/element:sldId',
    },
}
SOURCES = ['src/documents/ooxml.c', 'modules/spreadsheet/xml.c',
           'modules/zip/archive.c', 'modules/zip/deflate.c']
PROBE = r'''
#include "src/documents/ooxml.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
    unsigned char bytes[65536];
    size_t n = fread(bytes, 1, sizeof bytes, stdin);
    char *text = NULL;
    if (argc != 2 || !feof(stdin) || ferror(stdin)) return 2;
    if (!ziran_ooxml_text(bytes, n, argv[1][0] == 'p', &text)) return text ? 2 : 1;
    if (!text || fputs(text, stdout) < 0) return 2;
    free(text);
    return 0;
}
'''


def inputs(path, native):
    files = [HERE, path, office.PINS, Path(office.__file__), HERE.with_name('refresh_formats.py'),
             Path(formats.__file__), ROOT / 'scripts/coverage_validation.py']
    if native:
        files += [ROOT / p for p in SOURCES + ['src/documents/ooxml.h', 'modules/spreadsheet/xml.h',
                  'modules/formula/engine.h', 'modules/zip/archive.h', 'modules/zip/deflate.h',
                  'modules/text/ziran_text.h']]
    for file in sorted(files):
        relative = file.relative_to(ROOT)
        repo = ROOT / 'modules' / relative.parts[1] if relative.parts[0] == 'modules' else ROOT
        local = str(file.relative_to(repo))

        def git(*args):
            return subprocess.check_output(['git', *args], cwd=repo, text=True).strip()

        tracked = bool(git('ls-files', '--', local))
        modified = not tracked or bool(git('diff', 'HEAD', '--name-only', '--', local))
        item = dict(path=str(relative), sha256=sha256(file.read_bytes()).hexdigest(),
                    tracked=tracked, modified=modified)
        if repo != ROOT and not modified:
            origin = git('remote', 'get-url', 'origin').removesuffix('.git')
            if origin.startswith('https://git.waozi.xyz/'):
                item['source_url'] = f"{origin}/src/commit/{git('rev-parse', 'HEAD')}/{local}"
        yield item


def execute(name, folder):
    probe = Path(folder) / 'ooxml'
    subprocess.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-ffunction-sections',
                    '-fdata-sections', '-Wl,--gc-sections', *SOURCES, '-x', 'c', '-', '-o', str(probe)],
                   input=PROBE, text=True, check=True, cwd=ROOT)
    artifacts = {'probe': sha256(probe.read_bytes()).hexdigest()}
    results = []
    cases = [('reader/' + key, key, False) for key in COMMON | SPECIFIC[name]]
    cases += [('ecma2.zip/opc-relationships.xsd/' + key, key, False) for key in OPC]
    cases += [('ecma1.zip/' + label, key, True) for key, label in STRICT_CASES[name].items()]
    for feature, key, strict in cases:
        raw, expected = package(name, key, strict)
        artifacts[feature] = sha256(raw).hexdigest()
        run = subprocess.run([probe, name], input=raw, stdout=subprocess.PIPE, timeout=10)
        if run.returncode not in (0, 1) or (run.returncode and run.stdout):
            raise ValueError(f'{name}/{feature}: reader probe exited {run.returncode}')
        actual = None if run.returncode else run.stdout.decode()
        state = 'pass' if actual == expected else 'fail'
        results.append(dict(id=feature, feature=feature, status=state, backends={'c99/native': state},
                            detail=f'Expected {expected!r}\nObserved {actual!r}'))
    return results, artifacts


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
            before = list(inputs(path, not args.inventory_only))
            results, artifacts = [], {}
            if not args.inventory_only:
                with tempfile.TemporaryDirectory() as folder:
                    results, artifacts = execute(name, folder)
            if any(sha256((ROOT / f['path']).read_bytes()).hexdigest() != f['sha256'] for f in before):
                raise ValueError(f'{name}: inputs changed during measurement')
            reports[name] = report(name, data, results, before, artifacts)
            print(reports[name]['suite']['summary'])
    if args.output:
        args.output.write_text(json.dumps(reports, indent=2) + '\n')


if __name__ == '__main__':
    main()
