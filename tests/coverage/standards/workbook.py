#!/usr/bin/env python3
"""Measure actual native workbook paths with authored inputs and independent XML/CSV reads."""
import argparse
import csv
import gzip
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape
import zipfile

import formats

ROOT = formats.ROOT
VALUES = [['alpha', '2'], ['comma,quote"', '3']]
MAIN = 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'
OFFICE = 'urn:oasis:names:tc:opendocument:xmlns:office:1.0'
TABLE = 'urn:oasis:names:tc:opendocument:xmlns:table:1.0'
TEXT = 'urn:oasis:names:tc:opendocument:xmlns:text:1.0'


def fixtures(directory):
    paths = {kind: directory / ('input.' + kind) for kind in ('csv', 'ods', 'xlsx', 'gnumeric')}
    paths['csv'].write_text('alpha,2\r\n"comma,quote""",3\r\n')
    cells = ''.join(f'<gnm:Cell Row="{r}" Col="{c}" ValueType="{40 if c else 60}">{escape(value)}</gnm:Cell>'
                    for r, row in enumerate(VALUES) for c, value in enumerate(row))
    paths['gnumeric'].write_text('<?xml version="1.0"?><gnm:Workbook xmlns:gnm="http://www.gnumeric.org/v10.dtd"><gnm:Version Epoch="1" Major="12" Minor="57" Full="1.12.57"/><gnm:SheetNameIndex><gnm:SheetName>Sheet1</gnm:SheetName></gnm:SheetNameIndex><gnm:Sheets><gnm:Sheet><gnm:Name>Sheet1</gnm:Name><gnm:MaxCol>1</gnm:MaxCol><gnm:MaxRow>1</gnm:MaxRow><gnm:Cells>' + cells + '</gnm:Cells></gnm:Sheet></gnm:Sheets></gnm:Workbook>')
    rows = ''.join('<table:table-row>' + ''.join(
        (f'<table:table-cell office:value-type="float" office:value="{v}"><text:p>{v}</text:p></table:table-cell>' if c else
         f'<table:table-cell office:value-type="string"><text:p>{escape(v)}</text:p></table:table-cell>')
        for c, v in enumerate(row)) + '</table:table-row>' for row in VALUES)
    with zipfile.ZipFile(paths['ods'], 'w') as archive:
        archive.writestr('mimetype', 'application/vnd.oasis.opendocument.spreadsheet')
        archive.writestr('META-INF/manifest.xml', '<manifest:manifest xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0" manifest:version="1.2"><manifest:file-entry manifest:full-path="/" manifest:media-type="application/vnd.oasis.opendocument.spreadsheet"/><manifest:file-entry manifest:full-path="content.xml" manifest:media-type="text/xml"/></manifest:manifest>')
        archive.writestr('content.xml', f'<office:document-content xmlns:office="{OFFICE}" xmlns:table="{TABLE}" xmlns:text="{TEXT}" office:version="1.2"><office:body><office:spreadsheet><table:table table:name="Sheet1">{rows}</table:table></office:spreadsheet></office:body></office:document-content>')
    rows = ''.join(f'<row r="{r+1}">' + ''.join(
        f'<c r="{chr(65+c)}{r+1}"><v>{v}</v></c>' if c else
        f'<c r="A{r+1}" t="inlineStr"><is><t>{escape(v)}</t></is></c>'
        for c, v in enumerate(row)) + '</row>' for r, row in enumerate(VALUES))
    with zipfile.ZipFile(paths['xlsx'], 'w') as archive:
        archive.writestr('[Content_Types].xml', '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/><Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/></Types>')
        archive.writestr('_rels/.rels', '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/></Relationships>')
        archive.writestr('xl/workbook.xml', f'<workbook xmlns="{MAIN}" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets><sheet name="Sheet1" sheetId="1" r:id="rId1"/></sheets></workbook>')
        archive.writestr('xl/_rels/workbook.xml.rels', '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/></Relationships>')
        archive.writestr('xl/worksheets/sheet1.xml', f'<worksheet xmlns="{MAIN}"><sheetData>{rows}</sheetData></worksheet>')
    return paths


def independent_read(path):
    if path.suffix == '.csv':
        return list(csv.reader(io.StringIO(path.read_text(), newline='')))
    if path.suffix == '.gnumeric':
        data = path.read_bytes()
        document = ET.fromstring(gzip.decompress(data) if data[:2] == b'\x1f\x8b' else data)
        cells = { (int(node.attrib['Row']), int(node.attrib['Col'])): node.text or ''
                  for node in document.iter() if node.tag.split('}')[-1] == 'Cell' }
        return [[cells.get((r, c), '') for c in range(2)] for r in range(2)]
    with zipfile.ZipFile(path) as archive:
        assert archive.read('mimetype') == b'application/vnd.oasis.opendocument.spreadsheet'
        document = ET.fromstring(archive.read('content.xml'))
    rows = document.findall(f'.//{{{TABLE}}}table-row')[:2]
    result = []
    for row in rows:
        fields = []
        for cell in row.findall(f'{{{TABLE}}}table-cell'):
            value = cell.attrib.get(f'{{{OFFICE}}}value')
            if value is None:
                value = '\n'.join(''.join(p.itertext()) for p in cell.findall(f'{{{TEXT}}}p'))
            fields.extend([value] * min(2, int(cell.attrib.get(f'{{{TABLE}}}number-columns-repeated', '1'))))
        result.append(fields[:2])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--support-prefix', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--site', action='store_true')
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(ROOT):
        parser.error('output must be outside checkout')
    env = dict(os.environ)
    if args.support_prefix:
        env['PKG_CONFIG_PATH'] = ':'.join([*(str(p) for p in args.support_prefix.rglob('pkgconfig')), env.get('PKG_CONFIG_PATH', '')])
    packages = json.loads((ROOT / 'modules/gnumeric/native.json').read_text())['native']['packages']
    flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', *packages], env=env, text=True))
    makefile = (ROOT / 'Makefile').read_text()
    sources = [p for match in re.finditer(r'^ZX_(?:CORE|POSIX_HOST)\s*(?::=|\+=)\s*(.+)$', makefile, re.M) for p in match[1].split()]
    sources += ['src/zx/execute.c', 'modules/gnumeric/gnumeric.c', 'modules/gnumeric/dialogs.c', 'tests/coverage/standards/workbook.c']
    rows = formats.fixtures('workbook')
    suite, measured = formats.report('workbook', rows, [])
    before = {item['path']: item['sha256'] for item in measured['inputs']}
    extra = [ROOT / p for p in sources] + list((ROOT / 'src/zx').rglob('*.h')) + [Path(__file__)]
    hashes = {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in extra}
    results = []
    with tempfile.TemporaryDirectory(prefix='ziran-workbook-') as temporary:
        scratch = Path(temporary)
        binary = scratch / 'probe'
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Isrc', *sources, *flags, '-lm', '-ldl', '-o', str(binary)], cwd=ROOT, env=env, check=True)
        paths = fixtures(scratch)
        for row in rows:
            try:
                if row['operation'] == 'import':
                    output = subprocess.check_output([str(binary), str(paths[row['format']])], env=env, text=True, timeout=30)
                    actual = list(csv.reader(io.StringIO(output, newline='')))
                else:
                    output = scratch / ('output.' + row['format'])
                    subprocess.run([str(binary), str(paths['csv']), str(output)], env=env, check=True, timeout=30)
                    actual = independent_read(output)
                assert actual == VALUES, f'Expected {VALUES!r}; observed {actual!r}'
                result = dict(id=row['id'], feature=row['id'], status='pass', backends={'c/native-libspreadsheet': 'pass'})
            except (subprocess.SubprocessError, AssertionError, ET.ParseError, OSError, ValueError) as error:
                result = dict(id=row['id'], feature=row['id'], status='fail', detail=str(error), backends={'c/native-libspreadsheet': 'fail'})
            results.append(result)
        suite, measured = formats.report('workbook', rows, results)
        if before != {item['path']: item['sha256'] for item in measured['inputs']}:
            raise ValueError('Workbook provider/fixture inputs changed during execution')
        if hashes != {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in extra}:
            raise ValueError('Workbook input sources changed during execution')
        measured['artifacts'] = {'native_probe': hashlib.sha256(binary.read_bytes()).hexdigest()}
        measured['execution'] = 'C host consumer of current native provider; one sheet / four cell values per path; authored import files and independent CSV/XML save readers. No ZX image or portable workbook codec measured.'
        tracked = set(formats.site.git('ls-files').splitlines())
        modified = set(formats.site.git('diff', 'HEAD', '--name-only').splitlines())
        measured['inputs'] += [dict(path=p, sha256=digest, modified=p in modified or p not in tracked,
                                   tracked=p in tracked) for p, digest in hashes.items()
                              if p not in {r['path'] for r in measured['inputs']}]
        measured['dependencies'] = subprocess.check_output(['pkg-config', '--modversion', *packages], env=env, text=True).splitlines()
        measured['fixtures'] = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in paths.values()}
    args.output.write_text(json.dumps(dict(suite=suite, measurement=measured), indent=2) + '\n')
    if args.site:
        formats.site.write_suite('workbook', suite, measured)
    print(json.dumps(suite['summary']))


if __name__ == '__main__':
    main()
