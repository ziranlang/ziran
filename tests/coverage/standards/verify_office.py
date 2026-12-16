#!/usr/bin/env python3
"""Verify pinned publications and validate authored input parts independently."""
import argparse
from hashlib import sha256
import io
import json
from pathlib import Path
import tempfile
import urllib.request
import zipfile

from lxml import etree, html
import office


def validate(cache):
    def schema(path):
        return etree.XMLSchema(etree.parse(str(path)))

    for part in range(1, 4):
        doc = html.parse(str(cache / f'odf{part}.html'))
        anchors = set(doc.xpath('//@id') + doc.xpath('//a/@name'))
        for number, section, anchor in office.ODF.values():
            if part == number and anchor not in anchors:
                raise ValueError(f'Missing ODF link for Part {part} §{section}')
    schema(cache / 'gnumeric.xsd').assertValid(etree.parse(str(office.parts('gnumeric')[0])))
    for part, filename in [('content.xml', 'schema.rng'), ('META-INF/manifest.xml', 'manifest-schema.rng')]:
        rng = etree.RelaxNG(etree.parse(str(cache / filename)))
        rng.assertValid(etree.parse(str(office.FIXTURES / 'ods' / part)))
    if (office.FIXTURES / 'ods/mimetype').read_bytes() != b'application/vnd.oasis.opendocument.spreadsheet':
        raise ValueError('Invalid ODS mimetype')
    with tempfile.TemporaryDirectory() as scratch:
        for number, member in [(2, 'OpenPackagingConventions-XMLSchema.zip'),
                               (4, 'OfficeOpenXML-XMLSchema-Transitional.zip')]:
            with zipfile.ZipFile(cache / f'ecma{number}.zip') as archive:
                with zipfile.ZipFile(io.BytesIO(archive.read(member))) as files:
                    for item in files.namelist():
                        if item.endswith('.xsd') and Path(item).name == item:
                            (Path(scratch) / item).write_bytes(files.read(item))
        types, relationships, sheet = [schema(Path(scratch) / f'{name}.xsd')
                                        for name in ('opc-contentTypes', 'opc-relationships', 'sml')]
        for path in office.parts('xlsx'):
            validator = types if path.name == '[Content_Types].xml' else (
                relationships if path.name.endswith('.rels') else sheet)
            validator.assertValid(etree.parse(str(path)))
    return {name: office.input_digest(name) for name in office.SPREADSHEETS}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cache', type=Path, help='Directory for original documents outside the SDK')
    parser.add_argument('--download', action='store_true', help='Download missing reference documents')
    parser.add_argument('--record', action='store_true', help='Record newly validated fixture hashes')
    args = parser.parse_args()
    if args.cache.resolve().is_relative_to(Path(__file__).resolve().parents[3]):
        parser.error('Store the reference documents outside the checkout')
    args.cache.mkdir(exist_ok=True, parents=True)
    for key, pin in office.SOURCES.items():
        path = args.cache / key
        if not path.exists() and args.download:
            with urllib.request.urlopen(pin['url'], timeout=120) as response:
                data = response.read()
            if sha256(data).hexdigest() != pin['sha256']:
                raise ValueError(f'Unexpected download for {key}')
            path.write_bytes(data)
        if sha256(path.read_bytes()).hexdigest() != pin['sha256']:
            raise ValueError(f'Changed reference: {path}')
    print(f'{len(office.SOURCES)} specification and schema hashes verified')
    hashes = validate(args.cache)
    path = office.HERE / 'spreadsheet-inputs.json'
    if args.record:
        path.write_text(json.dumps(hashes, indent=2) + '\n')
    if hashes != json.loads(path.read_text()):
        raise ValueError('Authored fixture hashes changed')
    print('Gnumeric v10 XSD, ODF 1.2 document and manifest RNG, OPC and Transitional SpreadsheetML XSD passed')


if __name__ == '__main__':
    main()
