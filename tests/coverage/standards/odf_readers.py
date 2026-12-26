#!/usr/bin/env python3
"""Run ODT/ODP reader coverage. Regenerate with --refresh after refresh_formats.py.

Reuse the entire pinned ODF schema inventory, including declarations shared with
other document types. No credit for merely parsing a fixture containing a name.
"""
import argparse
import ctypes
from datetime import datetime, timezone
from hashlib import sha256
import io
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

import formats
import office

ROOT = formats.ROOT
COVERAGE = Path(__file__).resolve().parents[1]
ODS = COVERAGE / 'ods/inventory.json'
KINDS = {'odt': 'text', 'odp': 'presentation'}
VERSION = 'OpenDocument 1.2'


def inventory(name):
    shared = json.loads(ODS.read_text())
    sources = [office.SOURCES[key] for key in office.OFFICE['ods']]
    if shared['sources'][:len(sources)] != sources:
        raise ValueError('Refresh the pinned ODF sources first')
    features = []
    for category, count in [('schema.rng', 3423), ('manifest-schema.rng', 41)]:
        rows = [row for row in shared['features'] if row['category'] == category]
        if len(rows) != count:
            raise ValueError(f'Unexpected ODF 1.2 declaration count for {category}')
        features.extend(rows)
    for key, label in [('mime', 'Reject another document media type'),
                       ('content', 'Read deflated content.xml by path'),
                       ('crc', 'Reject damaged content.xml'),
                       ('missing', 'Reject packages without content.xml')]:
        features.append(dict(id='package/' + key, name=label, category='Package reader',
                             url=office.reference('ods', 2)))
    return {'$schema': '../inventory.schema.json', 'suite': name, 'sources': sources,
            'features': features, 'excluded': []}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--suites', choices=KINDS, nargs='+', default=list(KINDS))
    parser.add_argument('--inventory-only', action='store_true')
    parser.add_argument('--refresh', action='store_true')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if not args.output and not args.refresh:
        parser.error('--output is required unless refreshing inventories')
    reports = {}
    for name in args.suites:
        path = COVERAGE / name / 'inventory.json'
        data = inventory(name)
        if args.refresh:
            path.parent.mkdir(exist_ok=True)
            path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + '\n')
        if json.loads(path.read_text()) != data:
            raise ValueError(f'{name}: stale inventory, run --refresh')
        if args.output:
            reports[name] = report(name, data, path, args.inventory_only)
    if args.output:
        args.output.write_text(json.dumps(reports, indent=2) + '\n')


class Block(ctypes.Structure):
    _fields_ = [('kind', ctypes.c_int), ('level', ctypes.c_uint), ('text', ctypes.c_char_p)]


class Document(ctypes.Structure):
    _fields_ = [('blocks', ctypes.POINTER(Block)), ('count', ctypes.c_size_t)]


SOURCES = ['src/documents/odf.c', 'modules/spreadsheet/xml.c',
           'modules/zip/archive.c', 'modules/zip/deflate.c']


def build(folder):
    library = Path(folder) / 'odf.so'
    subprocess.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-fPIC',
                    '-ffunction-sections', '-fdata-sections', '-fvisibility=hidden',
                    '-shared', '-Wl,--gc-sections,-z,defs', *SOURCES, '-o', str(library)],
                   cwd=ROOT, check=True)
    native = ctypes.CDLL(str(library))
    native.odf_read.argtypes = [ctypes.POINTER(Document), ctypes.c_int, ctypes.c_char_p, ctypes.c_size_t]
    native.odf_read.restype = ctypes.c_bool
    native.odf_free.argtypes = [ctypes.POINTER(Document)]
    native.odf_free.restype = None
    return native


def read(native, name, raw):
    doc = Document()
    try:
        if not native.odf_read(ctypes.byref(doc), int(name == 'odp'), raw, len(raw)):
            if doc.count or doc.blocks:
                raise ValueError('Partial output after a failed read')
            return None
        return [(b.kind, b.level, b.text.decode()) for b in doc.blocks[:doc.count]]
    finally:
        native.odf_free(ctypes.byref(doc))


def package(name, body, *, fault='', pages=False):
    kind = KINDS[name]
    mime = 'application/vnd.oasis.opendocument.' + kind
    ns = 'urn:oasis:names:tc:opendocument:xmlns:'
    namespaces = dict(o='office', t='text', d='drawing', p='presentation', a='table')
    attrs = ' '.join(f'xmlns:{key}="{ns}{value}:1.0"' for key, value in namespaces.items())
    if name == 'odp' and not pages:
        body = f'<d:page d:name="A" d:master-page-name="Default"><d:frame><d:text-box>{body}</d:text-box></d:frame></d:page>'
    if fault == 'kind':
        kind = 'spreadsheet'
    content = (f'<o:document-content {attrs} o:version="1.2"><o:body><o:{kind}>'
               f'{body}</o:{kind}></o:body></o:document-content>')
    if fault == 'root':
        content = content.replace('document-content', 'document-styles')
    if fault == 'body':
        content = content.replace('o:body', 'o:styles')
    if fault == 'xml':
        content = content[:-1]
    manifest = (f'<m:manifest xmlns:m="{ns}manifest:1.0" m:version="1.2">'
                f'<m:file-entry m:full-path="/" m:media-type="{mime}"/>'
                '<m:file-entry m:full-path="content.xml" m:media-type="text/xml"/></m:manifest>')
    if fault == 'path':
        manifest = manifest.replace('content.xml', 'settings.xml')
    if fault == 'media':
        manifest = manifest.replace(mime, 'text/plain')
    if fault == 'manifest':
        manifest = manifest.replace('m:manifest', 'm:other')
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, 'w') as archive:
        def put(path, data, method=zipfile.ZIP_STORED):
            archive.writestr(zipfile.ZipInfo(path), data, compress_type=method)
        put('mimetype', mime if fault != 'mime' else 'application/vnd.oasis.opendocument.spreadsheet')
        put('META-INF/manifest.xml', manifest)
        put('styles.xml', '<styles/>')
        if fault != 'missing':
            put('content.xml', content, zipfile.ZIP_STORED if fault == 'crc' else zipfile.ZIP_DEFLATED)
    raw = stream.getvalue()
    return raw.replace(b'Visible', b'Damaged') if fault == 'crc' else raw


def cases(name):
    prefix = [(2, 0, 'A')] if name == 'odp' else []
    visible = '<t:p>Visible</t:p>'
    for key, fault in [('package/mime', 'mime'), ('package/missing', 'missing'),
                       ('package/crc', 'crc'), ('package/content', ''),
                       ('manifest-schema.rng/file-entry-attlist/attribute:manifest:full-path', 'path'),
                       ('manifest-schema.rng/file-entry-attlist/attribute:manifest:media-type', 'media'),
                       ('manifest-schema.rng/manifest/element:manifest:manifest', 'manifest'),
                       ('schema.rng/office-document-content/element:office:document-content', 'root'),
                       ('schema.rng/office-body/element:office:body', 'body'),
                       ('schema.rng/office-body-content/element:office:' + KINDS[name], 'kind')]:
        yield key, fault or 'content', package(name, visible, fault=fault), None if fault else prefix + [(0, 0, 'Visible')]
    yield 'package/content', 'truncated-xml', package(name, visible, fault='xml'), None
    for key, body, expected in [
        ('text-p/element:text:p', '<t:p> α &amp;  β </t:p><t:p/>', [(0, 0, 'α & β'), (0, 0, '')]),
        ('text-h/element:text:h', '<t:h t:outline-level="1">Title</t:h>', [(1, 1, 'Title')]),
        ('heading-attrs/attribute:text:outline-level', '<t:h t:outline-level="3">Item</t:h>', [(1, 3, 'Item')]),
        ('text-list-item/element:text:list-item', '<t:list><t:list-item><t:p>A</t:p><t:list><t:list-item><t:p>B</t:p></t:list-item></t:list></t:list-item></t:list>', [(0, 1, 'A'), (0, 2, 'B')]),
        ('office-annotation/element:office:annotation', '<t:p>A<o:annotation><t:p>Private</t:p></o:annotation>B</t:p>', [(0, 0, 'AB')]),
        ('table-table-cell/element:table:table-cell', '<a:table a:name="T"><a:table-column/><a:table-row><a:table-cell><t:p>Cell</t:p></a:table-cell></a:table-row></a:table>', [(0, 0, 'Cell')]),
    ]:
        yield 'schema.rng/' + key, 'text', package(name, body), prefix + expected
    for key, inline, expected in [
        ('element:text:span', '<t:span> x  y </t:span>', ' x y '),
        ('element:text:tab', '<t:tab/>', '\t'), ('element:text:line-break', '<t:line-break/>', '\n'),
        ('element:text:s', '<t:s/>', ' '), ('text:s/attribute:text:c', '<t:s t:c="4"/>', '    '),
        ('text:ruby/element:text:ruby-text', '<t:ruby><t:ruby-base>木</t:ruby-base><t:ruby-text>き</t:ruby-text></t:ruby>', '木'),
    ]:
        yield 'schema.rng/paragraph-content/' + key, 'inline', package(name, f'<t:p>A{inline}B</t:p>'), prefix + [(0, 0, 'A' + expected + 'B')]
    yield 'schema.rng/paragraph-content/text:s/attribute:text:c', 'limit', package(name, '<t:p><t:s t:c="999999999"/></t:p>'), None
    if name == 'odp':
        pages = '<d:page d:master-page-name="Default"/><d:page d:master-page-name="Default"/>'
        yield 'schema.rng/draw-page/element:draw:page', 'empty-slides', package(name, pages, pages=True), [(2, 0, ''), (2, 0, '')]
        pages = pages.replace('d:master-page-name', 'd:name="Ú &amp; V" d:master-page-name', 1)
        yield 'schema.rng/draw-page-attlist/attribute:draw:name', 'slide-name', package(name, pages, pages=True), [(2, 0, 'Ú & V'), (2, 0, '')]
        page = '<d:page d:master-page-name="Default"><p:notes><d:frame><d:text-box><t:p>Private</t:p></d:text-box></d:frame></p:notes></d:page>'
        yield 'schema.rng/presentation-notes/element:presentation:notes', 'notes', package(name, page, pages=True), [(2, 0, '')]


def inputs(path):
    paths = [Path(__file__).resolve(), path, ODS, office.PINS, Path(office.__file__),
             Path(formats.__file__), ROOT / 'scripts/coverage_validation.py']
    paths += [ROOT / p for p in SOURCES + ['src/documents/odf.h', 'modules/spreadsheet/xml.h',
              'modules/formula/engine.h', 'modules/zip/archive.h', 'modules/zip/deflate.h',
              'modules/text/ziran_text.h']]
    for file in sorted(paths):
        relative = file.relative_to(ROOT)
        repo = ROOT / relative.parts[0] / relative.parts[1] if relative.parts[0] == 'modules' else ROOT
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


def report(name, data, path, inventory_only):
    results = []
    artifacts = {}
    if not inventory_only:
        with tempfile.TemporaryDirectory() as folder:
            native = build(folder)
            for feature, case, raw, expected in cases(name):
                key = feature + '/' + case
                artifacts[key] = sha256(raw).hexdigest()
                actual = read(native, name, raw)
                state = 'pass' if actual == expected else 'fail'
                results.append(dict(id=key, feature=feature, status=state, backends={'c99/native': state},
                                    detail=f'Expected {expected!r}\nObserved {actual!r}'))
    passed = sum(row['status'] == 'pass' for row in results)
    summary = dict(cases=len(results), passed=passed, failed=len(results) - passed,
                   case_pass_percent=round(100 * passed / len(results), 2) if results else 0,
                   requirement_inventory_complete=False)
    suite = dict(name=name, inventory_version=VERSION, sources=data['sources'], features=[],
                 results=results, excluded=[], summary=summary)
    formats.site.validation.expand_inventory(suite)
    formats.site.validation.validate_inventory(suite, data)
    measured = dict(commit=formats.site.git('rev-parse', 'HEAD'), inputs=list(inputs(path)),
                    generated_at=datetime.now(timezone.utc).isoformat().replace('+00:00', 'Z'),
                    artifacts=artifacts, execution='Native C99 text reader' if results else 'Inventory only')
    print(name, summary)
    return dict(suite=suite, measurement=measured)


if __name__ == '__main__':
    main()
