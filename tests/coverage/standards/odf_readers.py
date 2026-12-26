#!/usr/bin/env python3
"""Run ODT/ODP reader coverage. Regenerate with --refresh after refresh_formats.py.

Reuse the entire pinned ODF schema inventory, including declarations shared with
other document types. No credit for merely parsing a fixture containing a name.
The optional checked C99 reader reports misplaced fields; its tests compare three
packages per declaration against lxml Relax NG. The artifact hash combines the
three binary SHA-256 digests in order (valid, moved, unrelated field). Run
odf_structure.py and odf_fragments.py to regenerate both portable tables.
Fragment cases check isolated named productions including shared ODF types.
Their artifacts combine sample digests in order, valid before invalid. The
inventory measures declarations, not rendering fidelity or full conformance.
"""
import argparse
import ctypes
from datetime import datetime, timezone
from hashlib import sha256
import io
import json
from pathlib import Path
from xml.sax.saxutils import escape
import subprocess
import tempfile
import zipfile

import formats
import office
import odf_structure
import odf_fragments

ROOT = formats.ROOT
COVERAGE = Path(__file__).resolve().parents[1]
ODS = COVERAGE / 'ods/inventory.json'
KINDS = {'odt': 'text', 'odp': 'presentation'}
PLACEMENT_KINDS = {**KINDS, 'ods': 'spreadsheet'}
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


def verify_examples(name, folder):
    from lxml import etree

    def grammar(key):
        pinned = odf_structure.SCHEMA if key == 'schema.rng' else odf_fragments.MANIFEST
        data = (folder / key if (folder / key).exists() else pinned).read_bytes()
        if sha256(data).hexdigest() != office.SOURCES[key]['sha256']:
            raise ValueError(f'Changed ODF grammar {key}')
        return etree.RelaxNG(etree.fromstring(data))

    document = grammar('schema.rng')
    manifest = grammar('manifest-schema.rng')
    checked = 0
    for feature, label, raw, expected, *_ in cases(name):
        if expected is None:
            continue
        with zipfile.ZipFile(io.BytesIO(raw)) as archive:
            for part, schema in [('content.xml', document), ('styles.xml', document),
                                 ('META-INF/manifest.xml', manifest)]:
                if not schema.validate(etree.fromstring(archive.read(part))):
                    raise ValueError(f'{name} {feature}/{label} {part}: {schema.error_log[0]}')
        checked += 1
    print(name, checked, 'positive packages passed both ODF 1.2 grammars')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--suites', choices=KINDS, nargs='+', default=list(KINDS))
    parser.add_argument('--inventory-only', action='store_true')
    parser.add_argument('--refresh', action='store_true')
    parser.add_argument('--check-schemas', type=Path, metavar='DIR',
                        help='Validate positive fixtures against pinned schema.rng and manifest-schema.rng')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if not args.output and not args.refresh and not args.check_schemas:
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
        if args.check_schemas:
            verify_examples(name, args.check_schemas)
        if args.output:
            reports[name] = report(name, data, path, args.inventory_only)
    if args.output:
        args.output.write_text(json.dumps(reports, indent=2) + '\n')


class Block(ctypes.Structure):
    _fields_ = [('kind', ctypes.c_int), ('level', ctypes.c_uint), ('text', ctypes.c_char_p)]


class Placement(ctypes.Structure):
    _fields_ = [('parent', ctypes.c_char_p), ('member', ctypes.c_char_p), ('attribute', ctypes.c_bool)]


class Document(ctypes.Structure):
    _fields_ = [('blocks', ctypes.POINTER(Block)), ('count', ctypes.c_size_t), ('styles', ctypes.c_void_p)]


SOURCES = ['src/documents/odf.c', 'src/documents/odf_fragment.c', 'modules/spreadsheet/xml.c',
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
    native.odf_read_checked.argtypes = native.odf_read.argtypes + [ctypes.POINTER(Placement)]
    native.odf_read_checked.restype = ctypes.c_bool
    native.odf_free.argtypes = [ctypes.POINTER(Document)]
    native.odf_free.restype = None
    native.odf_style_property.argtypes = [ctypes.POINTER(Document)] + [ctypes.c_char_p] * 4
    native.odf_style_property.restype = ctypes.c_char_p
    native.odf_check_fragment.argtypes = [ctypes.c_bool, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_size_t]
    native.odf_check_fragment.restype = ctypes.c_bool
    return native


def read(native, name, raw, queries=()):
    doc = Document()
    try:
        if not native.odf_read(ctypes.byref(doc), int(name == 'odp'), raw, len(raw)):
            if doc.count or doc.blocks:
                raise ValueError('Partial output after a failed read')
            return None
        if queries:
            values = []
            for query in queries:
                value = native.odf_style_property(ctypes.byref(doc), *(v.encode() for v in query))
                values.append(value.decode() if value is not None else None)
            return values
        return [(b.kind, b.level, b.text.decode()) for b in doc.blocks[:doc.count]]
    finally:
        native.odf_free(ctypes.byref(doc))


def package(name, body, *, fault='', pages=False, styles='', automatic=''):
    kind = PLACEMENT_KINDS[name]
    mime = 'application/vnd.oasis.opendocument.' + kind
    ns = 'urn:oasis:names:tc:opendocument:xmlns:'
    namespaces = dict(o='office', t='text', d='drawing', p='presentation', a='table')
    attrs = ' '.join(f'xmlns:{key}="{ns}{value}:1.0"' for key, value in namespaces.items())
    attrs += ' xmlns:xlink="http://www.w3.org/1999/xlink" xmlns:dc="http://purl.org/dc/elements/1.1/"'
    attrs += f' xmlns:of="{ns}of:1.2"'
    for prefix, space in [('s', 'style'), ('f', 'xsl-fo-compatible'), ('v', 'svg-compatible'),
                          ('c', 'chart'), ('m', 'smil-compatible'), ('z', 'dr3d')]:
        attrs += f' xmlns:{prefix}="{ns}{space}:1.0"'
    if name == 'odp' and not pages:
        body = f'<d:page d:name="A" d:master-page-name="Default"><d:frame><d:text-box>{body}</d:text-box></d:frame></d:page>'
    if fault == 'kind':
        kind = 'spreadsheet'
    content = (f'<o:document-content {attrs} o:version="1.2"><o:automatic-styles>{automatic}</o:automatic-styles><o:body><o:{kind}>'
               f'{body}</o:{kind}></o:body></o:document-content>')
    if fault == 'root':
        content = content.replace('document-content', 'document-styles')
    if fault == 'body':
        content = content.replace('o:body', 'o:styles')
    if fault == 'xml':
        content = content[:-1]
    manifest = (f'<m:manifest xmlns:m="{ns}manifest:1.0" m:version="1.2">'
                f'<m:file-entry m:full-path="/" m:media-type="{mime}"/>'
                '<m:file-entry m:full-path="styles.xml" m:media-type="text/xml"/>'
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
        put('styles.xml', f'<o:document-styles {attrs} o:version="1.2"><o:styles>{styles}</o:styles></o:document-styles>')
        if fault != 'missing':
            put('content.xml', content, zipfile.ZIP_STORED if fault == 'crc' else zipfile.ZIP_DEFLATED)
    raw = stream.getvalue()
    return raw.replace(b'Visible', b'Damaged') if fault == 'crc' else raw


def cases(name):
    yield from reader_cases(name)
    yield from style_cases(name)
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
    paths = [Path(__file__).resolve(), Path(odf_structure.__file__), odf_structure.SCHEMA,
             Path(odf_fragments.__file__), odf_fragments.MANIFEST, odf_fragments.HEADER,
             odf_structure.HEADER, path, ODS, office.PINS, Path(office.__file__),
             Path(formats.__file__), ROOT / 'scripts/coverage_validation.py']
    paths += [ROOT / p for p in SOURCES + ['src/documents/odf.h', 'modules/spreadsheet/xml.h',
              'modules/formula/engine.h', 'modules/zip/archive.h', 'modules/zip/deflate.h',
              'modules/text/ziran_text.h', 'modules/text/regex.h']]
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


def checked_read(native, name, raw):
    doc, issue = Document(), Placement()
    try:
        if native.odf_read_checked(ctypes.byref(doc), tuple(PLACEMENT_KINDS).index(name),
                                   raw, len(raw), ctypes.byref(issue)):
            return 'accepted'
        if doc.count or doc.blocks or doc.styles:
            raise ValueError('Partial document after placement failure')
        if not issue.parent or not issue.member:
            return 'rejected without a named placement diagnostic'
        kind = 'attribute' if issue.attribute else 'element'
        return f'rejected {kind} {issue.member.decode()} under {issue.parent.decode()}'
    finally:
        native.odf_free(ctypes.byref(doc))


def structure_results(native, name, results, artifacts):
    sample = '<a:table a:name="Data"><a:table-column/><a:table-row><a:table-cell/></a:table-row></a:table>'
    with zipfile.ZipFile(io.BytesIO(package(name, sample if name == 'ods' else '<t:p>Sample</t:p>'))) as archive:
        common = {p: archive.read(p) for p in archive.namelist()}

    def pack(part, xml):
        stream = io.BytesIO()
        with zipfile.ZipFile(stream, 'w') as archive:
            for path, data in common.items():
                archive.writestr(zipfile.ZipInfo(path), xml if path == part else data)
        return stream.getvalue()

    tested = {r['feature'] for r in results}
    for probe in odf_structure.probes(PLACEMENT_KINDS[name], tested):
        feature, part, owner, member, attr, valid, moved, alternate, unrelated, other = probe
        kind = 'attribute' if attr else 'element'
        expected = ['accepted', f'rejected {kind} {member} under {alternate}',
                    f'rejected {kind} {other} under {owner}']
        packages = [pack(part, xml) for xml in (valid, moved, unrelated)]
        actual = [checked_read(native, name, raw) for raw in packages]
        key = feature + '/placement'
        artifacts[key] = sha256(b''.join(sha256(raw).digest() for raw in packages)).hexdigest()
        state = 'pass' if actual == expected else 'fail'
        detail = (f'ODF 1.2 placement in {part}, {kind} {member} under {owner}. '
                  f'Expected {expected!r}\nObserved {actual!r}')
        results.append(dict(id=key, feature=feature, status=state, backends={'c99/native': state}, detail=detail))


def report(name, data, path, inventory_only):
    results = []
    artifacts = {}
    if not inventory_only:
        with tempfile.TemporaryDirectory() as folder:
            native = build(folder)
            for feature, case, raw, expected, *query in cases(name):
                key = feature + '/' + case
                if key in artifacts:
                    raise ValueError(f'Duplicate case {key}')
                artifacts[key] = sha256(raw).hexdigest()
                actual = read(native, name, raw, *query)
                state = 'pass' if actual == expected else 'fail'
                results.append(dict(id=key, feature=feature, status=state, backends={'c99/native': state},
                                    detail=f'Expected {expected!r}\nObserved {actual!r}'))
            structure_results(native, name, results, artifacts)
            odf_fragments.measure(native, data, results, artifacts, KINDS[name])
    passed = sum(row['status'] == 'pass' for row in results)
    summary = dict(cases=len(results), passed=passed, failed=len(results) - passed,
                   case_pass_percent=round(100 * passed / len(results), 2) if results else 0,
                   requirement_inventory_complete=False)
    summary['fragment_cases'] = sum(r['id'].endswith('/fragment') for r in results)
    summary['placement_cases'] = sum(r['id'].endswith('/placement') for r in results)
    suite = dict(name=name, inventory_version=VERSION, sources=data['sources'], features=[],
                 results=results, excluded=[], summary=summary)
    formats.site.validation.expand_inventory(suite)
    formats.site.validation.validate_inventory(suite, data)
    if not inventory_only:
        formats.site.validation.validate_scores(suite)
    measured = dict(commit=formats.site.git('rev-parse', 'HEAD'), inputs=list(inputs(path)),
                    generated_at=datetime.now(timezone.utc).isoformat().replace('+00:00', 'Z'),
                    artifacts=artifacts, execution='Native C99 text, style, placement and fragment reader' if results else 'Inventory only')
    print(name, summary)
    return dict(suite=suite, measurement=measured)



# These examples check the rendered string stored in each field. They make no
# claim about recalculation, external data access or navigation to a target.
FIELDS = {
    'author-name': 'Ana Muñoz', 'author-initials': 'AM', 'creator': 'Kai Li',
    'initial-creator': 'Zoë Lee', 'title': 'Wind & Water', 'subject': 'Estuaries',
    'keywords': 'river, delta', 'description': 'Tidal flows < 2 m/s',
    'creation-date': '15 May 2020', 'creation-time': '09:35',
    'modification-date': '2 June 2021', 'modification-time': '18:12:45',
    'print-date': '3 June 2021', 'print-time': '07:49', 'printed-by': 'Editor',
    'editing-cycles': '26', 'editing-duration': '4 h 15 min',
    'file-name': 'Informe.odt', 'template-name': 'Research.ott',
    'page-number': 'xvii', 'page-variable-get': '42', 'chapter': 'IV. Results',
    'sender-firstname': 'Lucía', 'sender-lastname': 'Díaz', 'sender-initials': 'LD',
    'sender-company': 'A & B', 'sender-position': 'Archivist', 'sender-title': 'Dr.',
    'sender-street': '15 Elm St', 'sender-city': 'Asunción', 'sender-country': 'Paraguay',
    'sender-postal-code': '001001', 'sender-state-or-province': 'Central',
    'sender-phone-work': '+595 21 000', 'sender-phone-private': '+595 22 001',
    'sender-email': 'contact@ziran-lang.org', 'sender-fax': '+595 23 002',
    'date': 'Monday, 6 June', 'time': '8:30 pm', 'text-input': 'Edited response',
    'placeholder': '<Recipient>', 'user-defined': 'Draft B', 'variable-get': '€12.50',
    'variable-input': 'New input', 'variable-set': 'Visible assignment',
    'user-field-get': 'Stored value', 'user-field-input': 'Entered value',
    'expression': '36.5%', 'sequence': 'IV', 'sequence-ref': 'Figure IV',
    'note-ref': 'vii', 'table-formula': '1,024.00', 'meta': 'Linked metadata',
    'meta-field': 'Formatted metadata', 'sheet-name': 'Annual totals',
}
FIELD_ATTRIBUTES = {
    'date': 't:date-value="2022-06-06"', 'time': 't:time-value="20:30:00"',
    'chapter': 't:display="number-and-name" t:outline-level="1"',
    'placeholder': 't:placeholder-type="text"', 'user-defined': 't:name="Revision"',
    'variable-get': 't:name="Cost"', 'variable-input': 't:name="Input" o:value-type="string"',
    'variable-set': 't:name="Result" o:value-type="string" t:display="value"',
    'user-field-get': 't:name="Status"', 'user-field-input': 't:name="Owner"',
    'expression': 't:formula="of:=0.365" o:value-type="percentage" o:value="0.365"',
    'sequence': 't:name="Figure" t:ref-name="fig4" t:formula="of:=4"',
    'sequence-ref': 't:ref-name="fig4" t:reference-format="category-and-value"',
    'note-ref': 't:ref-name="ftn7" t:note-class="footnote" t:reference-format="text"',
    'table-formula': 't:formula="of:=1024"', 'meta': 'xml:id="topic"',
    'meta-field': 'xml:id="field"',
}


def reader_cases(name):
    prefix = [(2, 0, 'A')] if name == 'odp' else []
    paragraph = 'paragraph-content/element:text:'

    def blocks(key, label, body, expected):
        return 'schema.rng/' + key, label, package(name, body), prefix + [(0, 0, s) for s in expected]

    def inline(key, label, markup, value):
        return blocks(key, label, f'<t:p>Left[{markup}]Right</t:p>', [f'Left[{value}]Right'])

    for field, value in FIELDS.items():
        attrs = FIELD_ATTRIBUTES.get(field, '')
        markup = f'<t:{field} {attrs}>{escape(value)}</t:{field}>'
        yield inline(paragraph + field, 'saved-display-text', markup, value)

    yield inline('text-a/element:text:a', 'link-label',
                 '<t:a xlink:type="simple" xlink:href="https://ziran-lang.org/">Visit <t:span>Ziran</t:span></t:a>', 'Visit Ziran')
    yield inline(paragraph + 'script', 'omit-script-source',
                 '<t:script>Private source</t:script>', '')
    yield inline('text-soft-page-break/element:text:soft-page-break', 'flow-across-break',
                 'One<t:soft-page-break/>Two', 'OneTwo')
    yield inline('office-binary-data/element:office:binary-data', 'omit-image-bytes',
                 '<d:frame t:anchor-type="as-char"><d:image><o:binary-data>QUJD</o:binary-data></d:image></d:frame>', '')
    yield inline('office-annotation-end/element:office:annotation-end', 'annotated-range',
                 '<o:annotation o:name="c"><dc:creator>Reviewer</dc:creator><t:p>Private</t:p></o:annotation>'
                 'Reviewed<t:span> phrase</t:span><o:annotation-end o:name="c"/>', 'Reviewed phrase')
    yield blocks('office-annotation/element:office:annotation', 'multiline-comment',
                 '<t:p>A<o:annotation><t:p>Comment</t:p><t:p>Reply</t:p></o:annotation> B</t:p><t:p>C</t:p>', ['A B', 'C'])
    for key, kind, citation, body in [
        (paragraph + 'note', 'footnote', '1', 'Confidential note'),
        ('paragraph-content/text:note/element:text:note-citation', 'endnote', 'iv', 'End matter'),
        ('paragraph-content/text:note/element:text:note-body', 'footnote', '*', 'Hidden body'),
    ]:
        note = (f'<t:note t:id="n1" t:note-class="{kind}"><t:note-citation>{citation}</t:note-citation>'
                f'<t:note-body><t:p>{body}</t:p><t:p>Second line</t:p></t:note-body></t:note>')
        yield inline(key, kind + '-citation-only', note, citation)
    yield inline('paragraph-content/text:ruby/element:text:ruby-base', 'base-with-span',
                 '<t:ruby><t:ruby-base><t:span>東京</t:span></t:ruby-base><t:ruby-text>とうきょう</t:ruby-text></t:ruby>', '東京')
    for mark, stem in [('bookmark', 'text-bookmark'), ('reference-mark', 'paragraph-content')]:
        for suffix, label in [('', 'point'), ('-start', 'range-start'), ('-end', 'range-end')]:
            key = stem + (suffix if mark == 'bookmark' else '') + '/element:text:' + mark + suffix
            if suffix:
                markup = f'<t:{mark}-start t:name="anchor"/>{label}<t:{mark}-end t:name="anchor"/>'
            else:
                markup = f'{label}<t:{mark} t:name="anchor"/>'
            yield inline(key, 'preserve-marked-text', markup, label)

    yield from visibility_cases(inline, blocks)
    yield from structure_cases(name, blocks)
    yield from table_cases(name, blocks)


def visibility_cases(inline, blocks):
    paragraph = 'paragraph-content/element:text:'
    hidden = 't:condition="of:=true()" t:is-hidden="true"'
    yield inline(paragraph + 'hidden-text', 'suppress-hidden-run',
                 f'<t:hidden-text {hidden} t:string-value="Secret">Secret</t:hidden-text>', '')
    yield inline('text-hidden-text-attlist/attribute:text:is-hidden', 'hidden-empty-element',
                 '<t:hidden-text t:condition="of:=true()" t:is-hidden="true" t:string-value="Draft"/>', '')
    yield inline('text-hidden-text-attlist/attribute:text:string-value', 'visible-attribute',
                 '<t:hidden-text t:condition="of:=false()" t:is-hidden="false" t:string-value="A &amp; B"/>', 'A & B')
    yield blocks(paragraph + 'hidden-paragraph', 'retroactive-suppression',
                 f'<t:p>Before</t:p><t:p>Secret<t:hidden-paragraph {hidden}/>tail</t:p><t:p>After</t:p>', ['Before', 'After'])
    yield blocks('text-hidden-paragraph-attlist/attribute:text:is-hidden', 'false-then-true',
                 '<t:p>Keep<t:hidden-paragraph t:condition="of:=false()" t:is-hidden="false"/></t:p>'
                 f'<t:p><t:hidden-paragraph {hidden}/>Drop</t:p>', ['Keep'])
    for key, state, value in [
        (paragraph + 'conditional-text', 'true', 'Accepted'),
        ('text-conditional-text-attlist/attribute:text:current-value', 'false', 'Pending'),
        ('text-conditional-text-attlist/attribute:text:string-value-if-true', 'true', 'Released'),
        ('text-conditional-text-attlist/attribute:text:string-value-if-false', 'false', 'Review'),
    ]:
        markup = (f'<t:conditional-text t:condition="of:=[Ready]" t:current-value="{state}" '
                  't:string-value-if-true="Accepted" t:string-value-if-false="Pending"/>')
        if value == 'Released':
            markup = markup.replace('Accepted', 'Released')
        if value == 'Review':
            markup = markup.replace('Pending', 'Review')
        yield inline(key, 'cached-condition-' + state, markup, value)
    yield inline(paragraph + 'conditional-text', 'saved-result-without-condition-state',
                 '<t:conditional-text t:condition="of:=[Ready]" t:string-value-if-true="Yes" '
                 't:string-value-if-false="No">Yes</t:conditional-text>', 'Yes')
    yield inline(paragraph + 'variable-set', 'hidden-assignment',
                 '<t:variable-set t:name="secret" o:value-type="string" t:display="none">Private</t:variable-set>', '')
    yield inline(paragraph + 'user-field-get', 'hidden-user-value',
                 '<t:user-field-get t:name="secret" t:display="none">Private</t:user-field-get>', '')
    yield blocks('text-section/element:text:section', 'nested-sections',
                 '<t:section t:name="outer"><t:p>One</t:p><t:section t:name="inner"><t:p>Two</t:p></t:section></t:section>', ['One', 'Two'])
    yield blocks('text-section-attlist/attribute:text:display', 'hidden-section',
                 '<t:section t:name="secret" t:display="none"><t:p>Private</t:p></t:section>'
                 '<t:section t:name="public" t:display="true"><t:p>Public</t:p></t:section>', ['Public'])
    for mode in ('collapse', 'filter'):
        yield blocks('table-table-row-attlist/attribute:table:visibility', mode,
                     f'<a:table a:name="T"><a:table-column/><a:table-row a:visibility="{mode}">'
                     '<a:table-cell><t:p>Hidden</t:p></a:table-cell></a:table-row>'
                     '<a:table-row a:visibility="visible"><a:table-cell><t:p>Shown</t:p></a:table-cell></a:table-row></a:table>', ['Shown'])


def structure_cases(name, blocks):
    for key, kind, markup, expected in [
        ('text-tracked-changes/element:text:tracked-changes', 'deletion',
         'New<t:change t:change-id="c1"/> version', 'New version'),
        ('change-marks/element:text:change', 'deletion',
         'A<t:change t:change-id="c1"/>B', 'AB'),
        ('change-marks/element:text:change-start', 'insertion',
         '<t:change-start t:change-id="c1"/>Inserted<t:change-end t:change-id="c1"/> suffix', 'Inserted suffix'),
        ('change-marks/element:text:change-end', 'format-change',
         'Prefix <t:change-start t:change-id="c1"/><t:span>styled</t:span><t:change-end t:change-id="c1"/>!', 'Prefix styled!'),
    ]:
        # The tracked-changes prelude belongs to office:text, not a slide deck.
        if name != 'odt':
            continue
        removed = '<t:p>Deleted text</t:p>' if kind == 'deletion' else ''
        changes = (f'<t:tracked-changes><t:changed-region xml:id="c1" t:id="c1"><t:{kind}>'
                   '<o:change-info><dc:creator>Editor</dc:creator><dc:date>2021-01-01T12:00:00</dc:date>'
                   f'<t:p>Private edit comment</t:p></o:change-info>{removed}</t:{kind}>'
                   '</t:changed-region></t:tracked-changes>')
        body = f'<t:p>{markup}</t:p>'
        yield 'schema.rng/' + key, kind, package(name, changes + body), [(0, 0, expected)]
    yield blocks('text-numbered-paragraph/element:text:numbered-paragraph', 'numbered-body',
                 '<t:numbered-paragraph t:list-id="list1" t:level="1"><t:p>Item</t:p></t:numbered-paragraph>', ['Item'])
    yield blocks('table-table-row/element:table:table-row', 'row-order',
                 '<a:table a:name="Rows"><a:table-column/><a:table-row><a:table-cell><t:p>B</t:p></a:table-cell></a:table-row>'
                 '<a:table-row><a:table-cell><t:p>A</t:p></a:table-cell></a:table-row></a:table>', ['B', 'A'])
    if name == 'odp':
        for shape in ('rect', 'ellipse', 'circle', 'custom-shape', 'caption'):
            page = (f'<d:page d:name="Shapes" d:master-page-name="Default"><d:{shape}>'
                    f'<t:p>{shape} label</t:p><t:p>Second line</t:p></d:{shape}></d:page>')
            yield (f'schema.rng/draw-{shape}/element:draw:{shape}', 'shape-paragraphs',
                   package(name, page, pages=True), [(2, 0, 'Shapes'), (0, 0, shape + ' label'), (0, 0, 'Second line')])
        group = ('<d:page d:name="Group" d:master-page-name="Default"><d:g>'
                 '<d:rect><t:p>Before</t:p></d:rect><d:g><d:ellipse><t:p>Nested</t:p></d:ellipse></d:g>'
                 '<d:rect><t:p>After</t:p></d:rect></d:g></d:page>')
        yield ('schema.rng/draw-g/element:draw:g', 'nested-group-order', package(name, group, pages=True),
               [(2, 0, 'Group'), (0, 0, 'Before'), (0, 0, 'Nested'), (0, 0, 'After')])
        pages = ''.join(f'<d:page d:name="{n}" d:master-page-name="Default"><d:frame><d:text-box>'
                        f'<t:p>{n} body</t:p></d:text-box></d:frame></d:page>' for n in ('Z', 'B'))
        yield ('schema.rng/draw-text-box/element:draw:text-box', 'box-on-each-slide', package(name, pages, pages=True),
               [(2, 0, 'Z'), (0, 0, 'Z body'), (2, 0, 'B'), (0, 0, 'B body')])


def table_cases(name, blocks):
    def table(rows):
        return ('<a:table a:name="Report"><a:table-column a:number-columns-repeated="3"/>'
                + rows + '</a:table>')

    def row(label):
        return f'<a:table-row><a:table-cell><t:p>{label}</t:p></a:table-cell></a:table-row>'

    cell_key = 'table-table-cell-attlist/attribute:table:number-columns-repeated'
    row_key = 'table-table-row-attlist/attribute:table:number-rows-repeated'
    repeat = ('<a:table-row a:number-rows-repeated="2"><a:table-cell a:number-columns-repeated="2">'
              '<t:p>A</t:p><t:p>B</t:p></a:table-cell><a:table-cell><t:p>C</t:p></a:table-cell></a:table-row>')
    yield blocks(row_key, 'repeat-complete-row', table(row('First') + repeat + row('Last')),
                 ['First', 'A', 'B', 'A', 'B', 'C', 'A', 'B', 'A', 'B', 'C', 'Last'])
    yield blocks(cell_key, 'repeat-multiple-paragraphs', table(repeat.replace('rows-repeated="2"', 'rows-repeated="1"')),
                 ['A', 'B', 'A', 'B', 'C'])
    for feature, token in [(cell_key, 'columns-repeated'), (row_key, 'rows-repeated')]:
        for count in ('0', '-1', '999999999', '3.5'):
            body = table(row('Prior') + repeat.replace(token + '="2"', f'{token}="{count}"'))
            yield 'schema.rng/' + feature, 'invalid-' + count, package(name, body), None
    yield blocks('table-table-row-group-attlist/attribute:table:display', 'collapsed-group',
                 table('<a:table-row-group a:display="false">' + row('Hidden') + '</a:table-row-group>' + row('Shown')), ['Shown'])
    yield blocks('table-table-row-group/element:table:table-row-group', 'nested-visible-groups',
                 table('<a:table-row-group>' + row('Outer') + '<a:table-row-group>' + row('Inner') +
                       '</a:table-row-group>' + row('End') + '</a:table-row-group>'), ['Outer', 'Inner', 'End'])
    yield blocks('table-table-header-rows/element:table:table-header-rows', 'header-before-data',
                 table('<a:table-header-rows>' + row('Header') + '</a:table-header-rows>' + row('Data')), ['Header', 'Data'])
    yield blocks('table-table-rows/element:table:table-rows', 'rows-container',
                 table('<a:table-rows>' + row('First') + row('Second') + '</a:table-rows>'), ['First', 'Second'])
    yield blocks('table-covered-table-cell/element:table:covered-table-cell', 'merged-cell',
                 table('<a:table-row><a:table-cell a:number-columns-spanned="2"><t:p>Merged</t:p></a:table-cell>'
                       '<a:covered-table-cell><t:p>Old value</t:p></a:covered-table-cell>'
                       '<a:table-cell><t:p>End</t:p></a:table-cell></a:table-row>'), ['Merged', 'End'])


# Authored pairs of property values, independent of the inventory. Test both
# inheritance and an explicit override, using different XML prefixes from the API.
# These observations are resolved ODF style values, not raster comparisons.
STYLE_VALUES = {
    'text': '''
fo:color #336699 #bb2200
fo:country BR JP
fo:font-family Gentium Calibri
fo:font-size 10pt 16pt
fo:font-style italic normal
fo:font-variant small-caps normal
fo:font-weight bold 400
fo:hyphenate true false
fo:hyphenation-push-char-count 3 2
fo:hyphenation-remain-char-count 2 4
fo:language pt ja
fo:letter-spacing 1pt 2pt
fo:script Latn Cyrl
fo:text-transform uppercase lowercase
style:font-charset utf-8 x-symbol
style:font-family-generic roman swiss
style:font-name Gentium Fira
style:font-pitch fixed variable
style:font-relief embossed engraved
style:font-size-rel 2pt -1pt
style:font-style-name Oblique Regular
style:letter-kerning true false
style:rfc-language-tag pt-BR ja-JP
style:script-type latin asian
style:text-blinking false true
style:text-combine letters none
style:text-combine-end-char ) ]
style:text-combine-start-char ( [
style:text-line-through-text / X
style:text-line-through-text-style Strike Heavy
style:text-outline true false
style:text-rotation-angle 90 270
style:text-rotation-scale fixed line-height
style:text-scale 85% 110%
style:use-window-font-color true false
text:display none true
''',
    'paragraph': '''
fo:hyphenation-keep auto page
fo:hyphenation-ladder-count 2 4
fo:keep-together always auto
fo:line-height 110% 150%
fo:orphans 2 3
fo:text-align-last center justify
fo:text-indent 3mm 1cm
fo:widows 3 4
style:auto-text-indent true false
style:font-independent-line-spacing false true
style:join-border true false
style:justify-single-word false true
style:line-break strict normal
style:line-height-at-least 12pt 14pt
style:line-spacing 2pt 5pt
style:punctuation-wrap hanging simple
style:register-true true false
style:snap-to-layout-grid false true
style:tab-stop-distance 2cm 1cm
style:text-autospace none ideograph-alpha
style:vertical-align middle baseline
style:writing-mode-automatic true false
text:line-number 7 12
text:number-lines true false
''',
    'table': '''
style:may-break-between-rows true false
style:rel-width 30% 95%
style:width 10cm 14cm
table:align center left
table:border-model collapsing separating
table:display false true
''',
    'table-cell': '''
fo:wrap-option wrap no-wrap
style:cell-protect protected none
style:decimal-places 3 2
style:glyph-orientation-vertical auto 0
style:print-content true false
style:repeat-content false true
style:rotation-align center bottom
style:shrink-to-fit true false
style:text-align-source value-type fix
style:vertical-align middle top
''',
    'table-row': '''
fo:keep-together auto always
style:min-row-height 1cm 5mm
style:row-height 14pt 21pt
style:use-optimal-row-height true false
''',
    'table-column': '''
style:column-width 2cm 3cm
style:rel-column-width 2* 3*
style:use-optimal-column-width true false
''',
    'ruby': '''
style:ruby-align center left
style:ruby-position above below
''',
    'section': '''
style:protect true false
text:dont-balance-text-columns true false
''',
    'graphic-fill': '''
draw:fill solid gradient
draw:fill-color #003377 #116644
draw:fill-gradient-name Sunset Lagoon
draw:fill-hatch-name Cross Grid
draw:fill-hatch-solid true false
draw:fill-image-height 50% 1cm
draw:fill-image-name Tile Pattern
draw:fill-image-ref-point center top-left
draw:fill-image-ref-point-x 20% 75%
draw:fill-image-ref-point-y 35% 80%
draw:fill-image-width 2cm 3cm
draw:gradient-step-count 15 30
draw:opacity 30% 90%
draw:opacity-name Fade Shade
draw:secondary-fill-color #123456 #aabbcc
style:repeat stretch repeat
svg:fill-rule evenodd nonzero
''',
    'graphic': '''
draw:auto-grow-height true false
draw:auto-grow-width false true
draw:blue 10% 25%
draw:caption-angle 450 900
draw:caption-angle-type free fixed
draw:caption-escape 10% 60%
draw:caption-escape-direction horizontal vertical
draw:caption-fit-line-length false true
draw:caption-gap 3mm 1mm
draw:caption-line-length 1cm 2cm
draw:caption-type straight-line angled-line
draw:color-inversion false true
draw:color-mode greyscale mono
draw:contrast 25% 50%
draw:decimal-places 3 1
draw:end-guide 4mm 8mm
draw:end-line-spacing-horizontal 4mm 2mm
draw:end-line-spacing-vertical 3mm 1mm
draw:fit-to-contour true false
draw:fit-to-size false true
draw:frame-display-border false true
draw:frame-display-scrollbar true false
draw:frame-margin-horizontal 2px 3px
draw:frame-margin-vertical 4px 5px
draw:gamma 90% 120%
draw:green 20% 50%
draw:guide-distance 5mm 4mm
draw:guide-overhang 2mm 6mm
draw:image-opacity 75% 45%
draw:line-distance 1mm 3mm
draw:luminance 12% 25%
draw:marker-end Arrow Diamond
draw:marker-end-center true false
draw:marker-end-width 2mm 3mm
draw:marker-start Circle Square
draw:marker-start-center false true
draw:marker-start-width 3mm 5mm
draw:measure-align left-outside right-outside
draw:measure-vertical-align above below
draw:parallel true false
draw:placing below above
draw:red 15% 90%
draw:shadow visible hidden
draw:shadow-color #224466 #001122
draw:shadow-offset-x 3mm 1mm
draw:shadow-offset-y 2mm 6mm
draw:shadow-opacity 30% 65%
draw:show-unit true false
draw:start-guide 1cm 2cm
draw:start-line-spacing-horizontal 2mm 3mm
draw:start-line-spacing-vertical 4mm 1mm
draw:stroke solid dash
draw:stroke-dash Short Long
draw:stroke-linejoin bevel round
draw:symbol-color #ffffff #000000
draw:textarea-horizontal-align center left
draw:textarea-vertical-align middle top
draw:unit cm mm
draw:visible-area-height 2cm 4cm
draw:visible-area-left 1cm 3cm
draw:visible-area-top 3cm 2cm
draw:visible-area-width 6cm 7cm
draw:wrap-influence-on-position once-successive once-concurrent
fo:max-height 2cm 4cm
fo:max-width 3cm 6cm
fo:min-height 1cm 2cm
fo:min-width 2cm 1cm
fo:wrap-option wrap no-wrap
style:flow-with-text true false
style:horizontal-pos left center
style:horizontal-rel page paragraph
style:mirror none vertical
style:number-wrapped-paragraphs 2 3
style:overflow-behavior clip auto-create-new-frame
style:print-content true false
style:protect position size
style:run-through foreground background
style:shrink-to-fit true false
style:wrap left right
style:wrap-contour true false
style:wrap-contour-mode full outside
style:wrap-dynamic-threshold 2cm 3cm
svg:stroke-color #123abc #457def
svg:stroke-linecap round square
svg:stroke-opacity 50% 100%
svg:stroke-width 1pt 3pt
svg:x 1cm 2cm
text:animation scroll slide
text:animation-delay PT1S PT2S
text:animation-direction left right
text:animation-repeat 2 4
text:animation-start-inside true false
text:animation-steps 2mm 4mm
text:animation-stop-inside false true
''',
    'drawing-page': '''
draw:background-size full border
presentation:background-objects-visible true false
presentation:background-visible false true
presentation:display-date-time true false
presentation:display-footer false true
presentation:display-header true false
presentation:display-page-number false true
presentation:duration PT5S PT12S
presentation:transition-speed fast slow
presentation:transition-style fade-from-left fade-from-right
presentation:transition-type automatic manual
presentation:visibility hidden visible
smil:direction forward reverse
smil:fadeColor #112233 #445566
smil:subtype leftToRight topToBottom
smil:type barWipe boxWipe
''',
}


def property_examples():
    for group, examples in STYLE_VALUES.items():
        for line in examples.strip().splitlines():
            key, inherited, override = line.split()
            yield f'style-{group}-properties-attlist', group.removesuffix('-fill'), key, inherited, override
    for suffix, lang, country, script in [('asian', 'ja', 'JP', 'Jpan'), ('complex', 'ar', 'EG', 'Arab')]:
        for attr, a, b in [('language', lang, 'en'), ('country', country, 'US'), ('script', script, 'Latn'),
                           ('rfc-language-tag', lang + '-' + country, 'en-US'), ('font-name', 'Noto', 'Serif'),
                           ('font-family', 'Noto', 'Serif'), ('font-family-generic', 'roman', 'swiss'),
                           ('font-pitch', 'fixed', 'variable'), ('font-size', '10pt', '20pt'),
                           ('font-style', 'italic', 'normal'), ('font-style-name', 'Italic', 'Regular'),
                           ('font-size-rel', '3pt', '-1pt'), ('font-weight', 'bold', 'normal')]:
            yield 'style-text-properties-attlist', 'text', f'style:{attr}-{suffix}', a, b
    for line in ('overline', 'underline', 'line-through'):
        for prop, a, b in [('color', '#224466', '#cc3300'), ('style', 'solid', 'dotted'),
                           ('width', 'thin', 'bold'), ('type', 'single', 'double'),
                           ('mode', 'continuous', 'skip-white-space')]:
            yield 'style-text-properties-attlist', 'text', f'style:text-{line}-{prop}', a, b
    for side in ('', '-left', '-right', '-top', '-bottom'):
        margin = {'-top': 'vertical-', '-bottom': 'vertical-', '-left': 'horizontal-', '-right': 'horizontal-'}.get(side, '')
        yield f'common-{margin}margin-attlist', 'paragraph', 'fo:margin' + side, '1cm', '5mm'
        yield 'common-padding-attlist', 'paragraph', 'fo:padding' + side, '2mm', '4mm'
        yield 'common-border-attlist', 'paragraph', 'fo:border' + side, '1pt solid #aaaaaa', '2pt solid #333333'
        yield 'common-border-line-width-attlist', 'paragraph', 'style:border-line-width' + side, '1pt 2pt 1pt', '2pt 3pt 2pt'
    for key, attr, a, b in [('background-color-attlist', 'fo:background-color', '#00ccaa', 'transparent'),
                            ('break-attlist', 'fo:break-before', 'column', 'page'),
                            ('break-attlist', 'fo:break-after', 'page', 'auto'),
                            ('text-align', 'fo:text-align', 'center', 'end'),
                            ('writing-mode-attlist', 'style:writing-mode', 'lr-tb', 'rl-tb'),
                            ('shadow-attlist', 'style:shadow', '#555555 1pt 2pt', 'none')]:
        yield 'common-' + key, 'paragraph', attr, a, b


PREFIXES = {'fo': 'f', 'style': 's', 'text': 't', 'draw': 'd', 'svg': 'v', 'chart': 'c',
            'presentation': 'p', 'table': 'a', 'smil': 'm', 'dr3d': 'z'}


def style_cases(name):
    defaults = ('<s:default-style s:family="paragraph"><s:text-properties f:color="#112233"/></s:default-style>'
                '<s:style s:family="paragraph" s:name="DefaultChild"/>')
    raw = package(name, '<t:p t:style-name="DefaultChild">Default</t:p>', styles=defaults)
    yield ('schema.rng/style-default-style/element:style:default-style', 'family-default', raw,
           ['#112233', '#112233', None], [(family, style, 'text-properties', 'fo:color') for family, style in
                                         [('paragraph', 'DefaultChild'), ('paragraph', ''), ('text', '')]])
    families = ('<s:style s:family="paragraph" s:name="Same"><s:text-properties f:font-weight="bold"/></s:style>'
                '<s:style s:family="text" s:name="Same"><s:text-properties f:font-weight="normal"/></s:style>')
    raw = package(name, '<t:p t:style-name="Same"><t:span t:style-name="Same">Both</t:span></t:p>', styles=families)
    yield ('schema.rng/style-style-content/attribute:style:family', 'same-name-different-families', raw,
           ['bold', 'normal'], [(family, 'Same', 'text-properties', 'fo:font-weight') for family in ('paragraph', 'text')])
    for owner, family, key, base, override in property_examples():
        if family == 'drawing-page' and name != 'odp':
            continue
        namespace, local = key.split(':')
        attr = PREFIXES[namespace] + ':' + local
        group = family + '-properties'
        styles = (f'<s:style s:family="{family}" s:name="Base"><s:{group} {attr}="{base}"/></s:style>'
                  f'<s:style s:family="{family}" s:name="Middle" s:parent-style-name="Base"/>')
        automatic = (f'<s:style s:family="{family}" s:name="Inherited" s:parent-style-name="Middle"/>'
                     f'<s:style s:family="{family}" s:name="Override" s:parent-style-name="Base">'
                     f'<s:{group} {attr}="{override}"/></s:style>')
        raw = package(name, '<t:p>Sample</t:p>', styles=styles, automatic=automatic)
        queries = [(family, style, group, key) for style in ('Inherited', 'Override', 'Base', 'Absent')]
        yield f'schema.rng/{owner}/attribute:{key}', 'inherit-and-override', raw, [base, override, base, None], queries

    prefix = [(2, 0, 'A')] if name == 'odp' else []
    hidden = '<s:style s:family="text" s:name="Secret"><s:text-properties t:display="none"/></s:style>'
    auto = '<s:style s:family="text" s:name="Child" s:parent-style-name="Secret"/>'
    body = '<t:p>A<t:span t:style-name="Child">Private</t:span>B</t:p>'
    yield ('schema.rng/paragraph-content/text:span/attribute:text:style-name', 'hidden-span',
           package(name, body, styles=hidden, automatic=auto), prefix + [(0, 0, 'AB')])
    body = '<t:p t:style-name="Secret">Private</t:p><t:p>Public</t:p>'
    yield ('schema.rng/paragraph-attrs/attribute:text:style-name', 'hidden-paragraph',
           package(name, body, styles=hidden.replace('family="text"', 'family="paragraph"')), prefix + [(0, 0, 'Public')])
    body = ('<a:table a:name="Hidden" a:style-name="Secret"><a:table-column/><a:table-row>'
            '<a:table-cell><t:p>Private</t:p></a:table-cell></a:table-row></a:table><t:p>Visible</t:p>')
    table = '<s:style s:family="table" s:name="Secret"><s:table-properties a:display="false"/></s:style>'
    yield ('schema.rng/table-table-attlist/attribute:table:style-name', 'hidden-table',
           package(name, body, automatic=table), prefix + [(0, 0, 'Visible')])
    if name == 'odp':
        pages = ('<d:page d:name="Private" d:style-name="Secret" d:master-page-name="Default"/>'
                 '<d:page d:name="Visible" d:master-page-name="Default"/>')
        page_style = '<s:style s:family="drawing-page" s:name="Secret"><s:drawing-page-properties p:visibility="hidden"/></s:style>'
        yield ('schema.rng/draw-page-attlist/attribute:draw:style-name', 'hidden-slide',
               package(name, pages, pages=True, automatic=page_style), [(2, 0, 'Visible')])


if __name__ == '__main__':
    main()
