"""Measure the native PDF reader against independently authored PDF byte streams."""
import argparse
from base64 import a85encode
from datetime import datetime, timezone
from hashlib import sha256
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MODULE = ROOT / 'modules/pdf'
sys.path.insert(0, str(ROOT / 'scripts'))
import coverage_validation as validation
from operators import compare
from test_layers import compare_layers
from test_files import compare_files
from test_labels import compare_labels
from test_links import compare_links
from test_outlines import compare_outlines
from test_pages import compare_pages
from test_widgets import compare_widgets
from test_marked import compare_marked
import object_cases
from annotations import compare_annotations


def document(content, attributes='', compressed=False, *, resources='', extra=(), tree='',
             kids='4 0 R 3 0 R', media='0 0 120 80', contents='5 0 R', base_font='Helvetica', catalog='',
             page_count=2, parent='2 0 R', page_type='Page', root_type='Pages', pages='2 0 R'):
    def stream(data, encode=False):
        payload = zlib.compress(data) if encode else data
        filters = b' /Filter /FlateDecode' if encode else b''
        return b'<< /Length %d%s >>\nstream\n%s\nendstream' % (len(payload), filters, payload)

    objects = [f'<< /Type /Catalog /Pages {pages} {catalog} >>'.encode(),
               (f'<< /Type /{root_type} /Count {page_count} /Kids [{kids}] /MediaBox [{media}] {tree} '
                f'/Resources << /Font << /F1 7 0 R >> {resources} >> >>').encode(),
               b'<< /Type /Page /Parent 2 0 R /Contents 6 0 R /MediaBox [0 0 40 60] >>',
               f'<< /Type /{page_type} /Parent {parent} /Contents {contents} {attributes} >>'.encode(),
               stream(content.encode('latin1'), compressed), stream(b'BT /F1 12 Tf 3 20 Td (Two) Tj ET'),
               f'<< /Type /Font /Subtype /Type1 /BaseFont /{base_font} >>'.encode()]
    objects.extend(extra)
    data = bytearray(b'%PDF-1.7\n%\xf0\xe0\xd0\xc0\n')
    offsets = []
    for i, obj in enumerate(objects, 1):
        offsets.append(len(data))
        data.extend(b'%d 0 obj\n%s\nendobj\n' % (i, obj))
    xref = len(data)
    data.extend(b'xref\n0 %d\n0000000000 65535 f \n' % (len(objects) + 1))
    for pos in offsets:
        data.extend(b'%010d 00000 n \n' % pos)
    data.extend(b'trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(objects) + 1, xref))
    return data


def filtered_page(change=''):
    """Build independent stream, object and cross-reference filter chains."""
    pdf = bytearray(b'%PDF-1.7\n%\xf0\xe0\xd0\xc0\n')

    def emit(number, family, fields, body, outer, encoded):
        # Each inner Flate stream stores one horizontally differenced row.
        # Recompute offsets after each dictionary edit, keeping bytes fixed.
        delta = bytes((a-b) % 256 for a, b in zip(body, b'\0' + body))
        data = encoded(zlib.compress(delta))
        fields.update(Filter=f'[/{outer} /FlateDecode]', Length=len(data),
                      DecodeParms=f'[null << /Predictor 2 /Columns {len(body)} >>]')
        if change.startswith(family + '/'):
            key = change.split('/')[1]
            fields[key] = dict(Filter='[/FlateDecode /' + outer + ']', Length=len(data)-2,
                               DecodeParms='[null null]', Type='/Wrong', First=0, N=2,
                               Size=6, W='[1 4 2 0]', Index='[0 3 4 4]', Root='3 0 R')[key]
        dictionary = ' '.join(f'/{k} {v}' for k, v in fields.items())
        start = len(pdf)
        pdf.extend(f'{number} 0 obj\n<< {dictionary} >>\nstream\n'.encode() + data + b'\nendstream\nendobj\n')
        return start

    paint = emit(4, 'Stream', {}, b'0 0 1 rg 0 0 30 30 re f', 'RunLengthDecode',
                 lambda data: bytes([len(data)-1]) + data + b'\x80')
    parts = [b'<< /Type /Catalog /Pages 2 0 R >> ',
             b'<< /Type /Pages /Kids [3 0 R] /Count 1 /MediaBox [0 0 120 80] >> ',
             b'<< /Type /Page /Parent 2 0 R /Resources << >> /Contents 4 0 R >>']
    header = f'1 0 2 {len(parts[0])} 3 {len(parts[0])+len(parts[1])} '.encode()
    tree = emit(5, 'ObjectStream', dict(Type='/ObjStm', N=3, First=len(header)),
                header + b''.join(parts), 'ASCII85Decode', lambda data: a85encode(data, wrapcol=37) + b'~>')
    entries = [(0, 0, 65535), (2, 5, 0), (2, 5, 1), (2, 5, 2), (1, paint, 0), (1, tree, 0), (1, len(pdf), 0)]
    rows = b''.join(struct.pack('>BIH', *entry) for entry in entries)
    base = emit(6, 'XRefStream', dict(Type='/XRef', Size=7, Index='[0 3 3 4]', W='[1 4 2]', Root='1 0 R'),
                rows, 'ASCIIHexDecode', lambda data: data.hex(' ').encode() + b'>')
    pdf.extend(f'startxref\n{base}\n%%EOF\n'.encode())
    return bytes(pdf)


def revisions(forward=False):
    # PDF 1.7 compressed page tree with Up-predicted xref rows. An appended
    # classic xref replaces only the paint stream in the second revision.
    data = bytearray(b'%PDF-1.7\n%\xf0\xe0\xd0\xc0\n')

    def stream(number, attributes, body):
        offset = len(data)
        encoded = zlib.compress(body)
        data.extend(b'%d 0 obj\n<< %s /Filter /FlateDecode /Length %d >>\nstream\n%s\nendstream\nendobj\n'
                    % (number, attributes, len(encoded), encoded))
        return offset

    paint = stream(4, b'', b'1 0 0 rg 0 0 20 20 re f')
    header, objects = bytearray(), bytearray()
    for index, obj in enumerate([b'<< /Type /Catalog /Pages 2 0 R >> ',
                                 b'<< /Type /Pages /Kids [3 0 R] /Count 1 /MediaBox [0 0 120 80] >> ',
                                 b'<< /Type /Page /Resources << >> /Parent 2 0 R /Contents 4 0 R >> '], 1):
        header.extend(b'%d %d ' % (index, len(objects)))
        objects.extend(obj)
    tree = stream(5, b'/Type /ObjStm /N 3 /First %d' % len(header), header + objects)
    if forward:
        first = stream(7, b'/Type /XRef /Size 8 /Index [7 1] /W [1 4 2] /Root 1 0 R /Prev 0000000000',
                       struct.pack('>BIH', 1, len(data), 0))
    previous, rows = bytes(7), bytearray()
    for entry in [(0, 0, 65535), (2, 5, 0), (2, 5, 1), (2, 5, 2), (1, paint, 0), (1, tree, 0), (1, len(data), 0)]:
        row = struct.pack('>BIH', *entry)
        rows.extend(b'\x02' + bytes((a-b) % 256 for a, b in zip(row, previous)))
        previous = row
    base = stream(6, b'/Type /XRef /Size 7 /Root 1 0 R /W [1 4 2] /DecodeParms << /Predictor 12 /Columns 7 >>', rows)
    if forward:
        data.extend(b'startxref\n%d\n%%%%EOF\n' % first)
        for target in (base, first):
            yield bytes(data.replace(b'/Prev 0000000000', b'/Prev %010d' % target))
        return
    data.extend(b'startxref\n%d\n%%%%EOF\n' % base)
    yield bytes(data)
    update = stream(4, b'', b'0 0 1 rg 0 0 20 20 re f')
    data.extend(b'xref\n4 1\n%010d 00000 n \ntrailer\n<< /Size 7 /Root 1 0 R /Prev %d >>\nstartxref\n%d\n%%%%EOF\n'
                % (update, base, len(data)))
    yield bytes(data)


def execute(tmp):
    probe = tmp / 'probe'
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-I', MODULE,
                    HERE / 'probe.c', MODULE / 'reader.c', '-o', probe, *flags.split(), '-lm'], check=True)
    def invoke(first, second, data):
        return subprocess.check_output([probe, first, second], input=data, timeout=10)
    return measure(invoke), {'probe': sha256(probe.read_bytes()).hexdigest()}


def measure(invoke):
    results = []

    def read(data, page=0, edge=120, annotations=False, view=None, files=False, label=False, links=False, boxes=False, widgets=False):
        if widgets:
            page = '--widget-actions' if widgets == 'actions' else '--widgets'
        if boxes:
            page, edge = '--boxes', page
        if links == 'outlines':
            page, edge = '--outlines', page
        elif links == 'events':
            page, edge = '--page-actions', page
        elif links:
            page = '--links'
        if label:
            page, edge = '--label', page
        if files:
            page = '--files'
        output = invoke('--view', view, data) if view else invoke(str(page), str(edge), data)
        if output == b'rejected':
            return None
        header, body = output.split(b'\n', 1)
        count, w, h, width, height, length = map(int, header.split())
        text = body[:length]
        metadata, pixels = body[length:].split(b'\n', 1)
        if len(pixels) != width * height * 3:
            raise ValueError('Incomplete raster')

        def rgb(x, y):
            offset = 3 * (x + (height - 1 - y) * width)
            return pixels[offset:offset + 3].hex()
        if annotations or files or label or links or boxes or widgets:
            return json.loads(metadata), rgb
        return count, (w, h), (width, height), text.decode(), rgb

    def check(key, actual, expected):
        status = 'pass' if actual == expected else 'fail'
        results.append(dict(id=key, feature=key, status=status, backends={'c99/linux': status},
                            detail=f'Expected {expected!r}, observed {actual!r}'))

    data = document('BT /F1 16 Tf 8 40 Td (First) Tj ET')
    invalid = [b'not a PDF', data[:-30], data.replace(b'trailer\n<<', b'trailer\n<< /Encrypt 99 0 R')]
    check('reader/invalid', [read(sample) is None for sample in invalid], [True, True, True])
    check('reader/range', read(data, 2) is None, True)
    check('reader/edge', read(data, edge=4097) is None, True)
    count, size, raster, text, pixel = read(data)
    check('PageTreeNodeRoot/Count', count, 2)
    check('reader/inherited', size, (120, 80))
    check('reader/aspect', read(data, edge=240)[2], (240, 160))
    check('reader/background', pixel(110, 70), 'ffffff')
    check('reader/text', text, 'First')
    second = read(data, 1)
    check('reader/order', (text, second[3]), ('First', 'Two'))
    check('PageObject/MediaBox', second[1], (40, 60))
    check('PageObject/Rotate', read(document('', '/Rotate 90'))[1], (80, 120))
    check('PageObject/CropBox', read(document('', '/CropBox [10 5 50 65]'))[1], (40, 60))
    def observed_page(data):
        page = read(data)
        return None if page is None else (page[0], page[1], page[4](10, 10), page[4](45, 10))

    control = observed_page(filtered_page())
    blank = observed_page(document('', contents='null'))
    for family, fields in [('Stream', []), ('ObjectStream', ['Type', 'N', 'First']),
                           ('XRefStream', ['Type', 'Size', 'Index', 'W', 'Root'])]:
        for field in ['Length', 'Filter', 'DecodeParms', *fields]:
            key = family + '/' + field
            actual = [control, observed_page(filtered_page(key))]
            expected = [(1, (120, 80), '0000ff', 'ffffff'), None]
            if key == 'Stream/Length':
                actual.append(blank)
                expected.append((2, (120, 80), 'ffffff', 'ffffff'))
            check(key, actual, expected)
    forward, cyclic = revisions(forward=True)
    front = read(forward)
    check('XRefStream/Prev', [front and front[4](10, 10), read(cyclic)], ['ff0000', None])
    samples = [document('1 0 0 rg 0 0 30 30 re f', compressed=True), *revisions()]
    check('reader/flate', [read(sample)[4](10, 10) for sample in samples], ['ff0000', 'ff0000', '0000ff'])
    for op, value, color in [('rg', '0 1 0', '00ff00'), ('g', '0', '000000'),
                             ('sc', '0', '000000'), ('scn', '0', '000000')]:
        paint = read(document(f'1 g {value} {op} 10 10 30 30 re f'))[4]
        check('operator/' + op, paint(20, 20), color)
    for op, value, color in [('RG', '1 0 0', 'ff0000'), ('G', '0', '000000'),
                             ('SC', '0', '000000'), ('SCN', '0', '000000')]:
        paint = read(document(f'1 G {value} {op} 6 w 10 10 m 80 10 l S'))[4]
        check('operator/' + op, paint(30, 10), color)
    for op, commands, points, expected in [
        ('cm', '1 0 0 1 50 0 cm 0 0 20 20 re f', [(10, 10), (60, 10)], '01'),
        ('Q', 'q 1 g Q 0 0 20 20 re f', [(10, 10)], '1'),
        ('w', '10 w 0 10 m 60 10 l S', [(20, 13), (20, 19)], '10'),
        ('d', '[10 10] 0 d 4 w 0 10 m 60 10 l S', [(5, 10), (15, 10)], '10'),
        ('J', '1 J 10 w 10 10 m 60 10 l S', [(7, 10)], '1'),
        ('n', '0 0 20 20 re n 40 0 20 20 re f', [(10, 10), (50, 10)], '01'),
        ('re', '10 10 40 20 re f', [(9, 15), (11, 15), (49, 29), (51, 31)], '0110'),
        ('S', '4 w 10 10 40 40 re S', [(10, 20), (30, 30)], '10'),
        ('s', '4 w 10 10 m 50 10 l 50 50 l s', [(30, 30), (30, 20)], '10'),
        ('h', '4 w 10 10 m 50 10 l 50 50 l h S', [(30, 30)], '1'),
        ('W', '0 0 20 20 re W n 0 0 60 60 re f', [(10, 10), (30, 30)], '10'),
        ('W*', '0 0 60 60 re 10 10 20 20 re W* n 0 0 60 60 re f', [(5, 5), (20, 20)], '10'),
    ]:
        paint = read(document(commands))[4]
        check('operator/' + op, [paint(*p) for p in points], ['000000' if c == '1' else 'ffffff' for c in expected])
    for op in ('f', 'F', 'f*', 'B', 'B*', 'b', 'b*'):
        paint = read(document('6 w 10 10 50 50 re 20 20 30 30 re ' + op))[4]
        check('operator/' + op, [paint(x, 30) for x in (8, 15, 30)],
              ['000000' if op[0] in 'Bb' else 'ffffff', '000000', 'ffffff' if '*' in op else '000000'])
    for op, args in [('Tj', '(Hello)'), ('TJ', '[(He) 0 (llo)]'), ("'", '(Hello)'), ('"', '0 0 (Hello)')]:
        check('operator/' + op, read(document(f'BT /F1 12 Tf 14 TL 10 50 Td {args} {op} ET'))[3], 'Hello')
    compare(document, read, check)
    compare_layers(document, read, check)
    compare_annotations(document, read, check)
    compare_files(document, read, check)
    compare_labels(document, read, check)
    compare_links(document, read, check)
    compare_outlines(document, read, check)
    compare_pages(document, read, check)
    compare_widgets(document, read, check)
    compare_marked(document, read, check)
    results.extend(object_cases.measure(invoke, document))
    return results


def git(folder, *args):
    return subprocess.check_output(['git', '-C', folder, *args], text=True).strip()


def inputs():
    items = []
    for folder, names in [(HERE, ['run.py', 'object_cases.py', 'constraints.json', 'annotations.py', 'operators.py', 'test_layers.py', 'test_files.py', 'test_labels.py', 'test_links.py', 'test_outlines.py', 'test_pages.py', 'test_widgets.py', 'test_marked.py', 'refresh.py', 'inventory.json', 'probe.c']),
                          (MODULE, ['reader.h', 'reader.c', 'annotations.h', 'outlines.h', 'widgets.h', 'files.h', 'labels.h', 'links.h', 'number_tree.h', 'marked.h', 'dictionary.h', 'object_model.inc', 'objects.h', 'generate_model.py', 'pdf_text.h', 'glyphs.inc']), (ROOT / 'scripts', ['coverage_validation.py'])]:
        for name in names:
            path = folder / name
            tracked = bool(git(folder, 'ls-files', '--', name))
            item = dict(path=str(path.relative_to(ROOT)), sha256=sha256(path.read_bytes()).hexdigest(),
                        tracked=tracked, modified=not tracked or bool(git(folder, 'diff', 'HEAD', '--name-only', '--', name)))
            if folder == MODULE and not item['modified']:
                item['source_url'] = f"https://git.waozi.xyz/ziran/pdf/src/commit/{git(folder, 'rev-parse', 'HEAD')}/{name}"
            items.append(item)
    return items


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--suites', nargs='+', choices=['pdf'], default=['pdf'])
    parser.add_argument('--inventory-only', action='store_true')
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(ROOT):
        parser.error('Choose an output outside the checkout')
    inventory = json.loads((HERE / 'inventory.json').read_text())
    before = inputs()
    results, artifacts = [], {}
    if not args.inventory_only:
        with tempfile.TemporaryDirectory() as tmp:
            results, artifacts = execute(Path(tmp))
        operators = {f['id'] for f in inventory['features'] if f['id'].startswith('operator/')}
        missing = operators - {row['feature'] for row in results}
        if len(operators) != 73 or missing:
            raise ValueError(f'Incomplete PDF operator matrix: {sorted(missing)}')
    if [(i['path'], i['sha256']) for i in before] != [(i['path'], i['sha256']) for i in inputs()]:
        raise ValueError('Reader or test sources changed during measurement')
    passed = sum(r['status'] == 'pass' for r in results)
    structure = {r['feature'] for r in results if r['id'].startswith('structure/') and r['status'] == 'pass'}
    behavior = {r['feature'] for r in results if not r['id'].startswith('structure/') and r['status'] == 'pass'}
    summary = dict(structural_only_features=len(structure - behavior),
                   page_verified_features=len(behavior), cases=len(results), passed=passed, failed=len(results)-passed,
                   case_pass_percent=round(100*passed/len(results), 2) if results else 0,
                   requirement_inventory_complete=False,
                   object_structure_cases=sum(r['id'].startswith('structure/') for r in results),
                   page_behavior_cases=sum(not r['id'].startswith('structure/') for r in results))
    suite = dict(name='pdf', inventory_version=inventory['sources'][0]['version'], sources=inventory['sources'],
                 features=[], results=results, summary=summary)
    validation.expand_inventory(suite)
    validation.validate_inventory(suite, inventory)
    if results:
        validation.validate_scores(suite)
    measured = dict(commit=git(ROOT, 'rev-parse', 'HEAD'), inputs=before, artifacts=artifacts,
                    execution='Inventory only' if args.inventory_only else 'Shared C99 parser and Cairo painter executed on Linux. Structural passes do not establish rendering or feature semantics.',
                    generated_at=datetime.now(timezone.utc).isoformat().replace('+00:00', 'Z'))
    args.output.write_text(json.dumps({'pdf': dict(suite=suite, measurement=measured)}, indent=2) + '\n')
    print(summary)
    for row in results:
        if row['status'] == 'fail':
            print(row['id'], row['detail'])


if __name__ == '__main__':
    main()
