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
from xml.sax.saxutils import escape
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
    attrs += ' xmlns:xlink="http://www.w3.org/1999/xlink" xmlns:dc="http://purl.org/dc/elements/1.1/"'
    attrs += f' xmlns:of="{ns}of:1.2"'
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
    yield from reader_cases(name)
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
    'date': 't:date-value="2022-06-06"', 'time': 't:time-value="PT20H30M"',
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
                 '<t:script t:language="of:formula">Private source</t:script>', '')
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
    yield inline('text-hidden-text-attlist/attribute:text:is-hidden', 'numeric-true',
                 '<t:hidden-text t:condition="of:=true()" t:is-hidden="1" t:string-value="Draft"/>', '')
    yield inline('text-hidden-text-attlist/attribute:text:string-value', 'visible-attribute',
                 '<t:hidden-text t:condition="of:=false()" t:is-hidden="false" t:string-value="A &amp; B"/>', 'A & B')
    yield blocks(paragraph + 'hidden-paragraph', 'retroactive-suppression',
                 f'<t:p>Before</t:p><t:p>Secret<t:hidden-paragraph {hidden}/>tail</t:p><t:p>After</t:p>', ['Before', 'After'])
    yield blocks('text-hidden-paragraph-attlist/attribute:text:is-hidden', 'false-then-true',
                 '<t:p>Keep<t:hidden-paragraph t:condition="of:=false()" t:is-hidden="false"/></t:p>'
                 f'<t:p><t:hidden-paragraph {hidden}/>Drop</t:p>', ['Keep'])
    for key, state, value in [
        (paragraph + 'conditional-text', 'true', 'Accepted'),
        ('text-conditional-text-attlist/attribute:text:current-value', '0', 'Pending'),
        ('text-conditional-text-attlist/attribute:text:string-value-if-true', '1', 'Accepted'),
        ('text-conditional-text-attlist/attribute:text:string-value-if-false', 'false', 'Pending'),
    ]:
        markup = (f'<t:conditional-text t:condition="of:=[Ready]" t:current-value="{state}" '
                  't:string-value-if-true="Accepted" t:string-value-if-false="Pending"/>')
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
        removed = '<t:p>Deleted text</t:p>' if kind == 'deletion' else ''
        changes = (f'<t:tracked-changes><t:changed-region xml:id="c1" t:id="c1"><t:{kind}>'
                   '<o:change-info><dc:creator>Editor</dc:creator><dc:date>2021-01-01T12:00:00</dc:date>'
                   f'<t:p>Private edit comment</t:p></o:change-info>{removed}</t:{kind}>'
                   '</t:changed-region></t:tracked-changes>')
        body = f'<t:p>{markup}</t:p>'
        if name == 'odp':
            body = f'<d:page d:name="A" d:master-page-name="Default"><d:frame><d:text-box>{body}</d:text-box></d:frame></d:page>'
        yield ('schema.rng/' + key, kind, package(name, changes + body, pages=True),
               ([(2, 0, 'A')] if name == 'odp' else []) + [(0, 0, expected)])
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


if __name__ == '__main__':
    main()
