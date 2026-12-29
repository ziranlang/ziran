"""Nested page trees, physical dimensions and production boxes."""
from operators import stream
from test_links import linked_index


FORM = '/Type /XObject /Subtype /Form /BBox [0 0 120 80]'
MARK = '0 0 60 80 re f'
CROP = '/CropBox [10 10 110 70]'
BOXES = '/BleedBox [11 11 109 69] /TrimBox [12 12 108 68] /ArtBox [15 15 105 65]'


def nested(document, fields='', leaf='', node_type='Pages', node_parent='2 0 R',
           children='4 0 R 9 0 R', count=2, root_color=10, **options):
    branch = (f'<< /Type /{node_type} /Parent {node_parent} /Kids [{children}] '
              f'/Count {count} {fields} >>').encode()
    other = b'<< /Type /Page /Parent 8 0 R /Contents 6 0 R /MediaBox [0 0 50 70] >>'
    extra = [branch, other, stream(FORM, '1 0 0 rg '+MARK), stream(FORM, '0 0 1 rg '+MARK)]
    options.setdefault('parent', '8 0 R')
    return document('/Mark Do', attributes=leaf, kids='8 0 R 3 0 R', page_count=3,
                    resources=f'/XObject << /Mark {root_color} 0 R >>', extra=extra, **options)


def compare_pages(document, read, check):
    def size(**opts):
        page = read(nested(document, **opts))
        return page[1] if page else None

    for key, opts in [('Catalog/Pages', dict(pages='2 1 R')), ('PageTreeNodeRoot/Type', dict(root_type='Page')),
                      ('PageTreeNode/Type', dict(node_type='NotPages')), ('PageTreeNode/Parent', dict(node_parent='8 0 R')),
                      ('PageObject/Type', dict(page_type='Leaf')), ('PageObject/Parent', dict(parent='2 0 R')),
                      ('PageTreeNode/Count', dict(count=0))]:
        check(key, [size(), size(**opts)], [(120, 80), None])
    check('PageTreeNode/Kids', [size(children=k) for k in ('4 0 R 9 0 R', '9 0 R 4 0 R')],
          [(120, 80), (50, 70)])
    check('ArrayOfPageTreeNodeKids/*', [read(nested(document, children=k), 1) is not None
                                       for k in ('4 0 R 9 0 R', '4 0 R 9 1 R')], [True, False])
    assert read(nested(document), 2)[1] == (40, 60)
    assert size(children='8 0 R') is None and size(parent='8 1 R') is None
    for key, fields, override, expected in [('MediaBox', '[0 0 110 60]', '[0 0 30 50]', [(110, 60), (30, 50)]),
                                            ('CropBox', '[10 10 110 70]', '[0 0 40 20]', [(100, 60), (40, 20)]),
                                            ('Rotate', '-90', '180', [(80, 120), (120, 80)])]:
        prefix = '/'+key+' '
        check('PageTreeNode/'+key, [size(fields=prefix+fields, leaf=prefix+value)
                                    for value in ('null', override)], expected)
    def color(**opts):
        return read(nested(document, **opts))[4](20, 20)
    check('PageTreeNodeRoot/Resources', [color(root_color=i) for i in (10, 11)], ['ff0000', '0000ff'])
    resources = '/Resources << /XObject << /Mark 11 0 R >> >>'
    check('PageTreeNode/Resources', [color(fields=v) for v in ('', resources)], ['ff0000', '0000ff'])
    assert color(fields=resources, leaf=resources.replace('11 0 R', '10 0 R')) == 'ff0000'
    def boxes(fields):
        return read(nested(document, fields=CROP, leaf=fields), boxes=True)[0]
    default, production = boxes(''), boxes(BOXES)
    for key, rect in [('BleedBox', [11, 11, 109, 69]), ('TrimBox', [12, 12, 108, 68]), ('ArtBox', [15, 15, 105, 65])]:
        check('PageObject/'+key, [default[key], production[key]], [[10, 10, 110, 70], rect])
    assert boxes('/ArtBox [105 65 15 15]')['ArtBox'] == production['ArtBox']
    assert size(fields='/CropBox [150 65 -10 10]') == (120, 55)
    assert size(fields='/CropBox [125 0 135 10]') is None
    assert size(fields='/UserUnit 2 /Rotate 45') is None
    assert size(fields='/UserUnit 2') == (120, 80)  # Not inheritable.
    for bad in ('0', '-1', '/Wrong'):
        assert size(leaf='/UserUnit '+bad) is None
    # A fixed edge preserves the raster. Physical zoom changes layer visibility.
    observed = []
    for unit in ('1', '1.5'):
        pdf = document('/OC /Layer BDC 0 0 60 80 re f EMC', attributes='/UserUnit '+unit,
                       resources='/Properties << /Layer 8 0 R >>',
                       extra=[b'<< /Type /OCG /Name (Zoom) /Usage << /Zoom << /min 1 >> >> >>'],
                       catalog='/OCProperties << /OCGs [8 0 R] /D << /AS [<< /Event /View /Category [/Zoom] /OCGs [8 0 R] >>] >> >>')
        _, physical, raster, _, pixel = read(pdf)
        observed.append((physical, raster, pixel(20, 20)))
    check('PageObject/UserUnit', observed, [((120, 80), (120, 80), '000000'), ((180, 120), (120, 80), 'ffffff')])
    assert boxes('/UserUnit 1.125 /Rotate -90')['size'] == [67.5, 112.5]
    # The second branch begins after 16 leaves. Equal local indices must
    # remain distinct, including on a cache hit after visiting the other branch.
    branches = []
    for parent, start in ((8, 10), (9, 26)):
        kids = ' '.join(f'{i} 0 R' for i in range(start, start+16))
        branches.append(f'<< /Type /Pages /Count 16 /Parent 2 0 R /Kids [{kids}] >>'.encode())
    leaves = [f'<< /Type /Page /Parent {p} 0 R >>'.encode() for p in (8, 9) for _ in range(16)]
    targets = [25, 41, 12, 28, 25, 41]
    notes = [f'<< /Subtype /Link /Rect [0 0 10 10] /Dest [{n} 0 R /Fit] >>'.encode() for n in targets]
    refs = ' '.join(f'{i} 0 R' for i in range(42, 48))
    data = document('', attributes=f'/Annots [{refs}]', kids='4 0 R 8 0 R 9 0 R 3 0 R',
                    page_count=34, extra=branches+leaves+notes)
    result = read(data, links=True)[0]
    assert result['complete'] and [link['page'] for link in result['links']] == [16, 32, 3, 19, 16, 32]
    # Both orders exceed the old repeated sibling-scan budget on a wide tree.
    for ascending in (False, True):
        data = linked_index(document, 480, 6200, ascending)
        result, pixel = read(data, links=True)
        assert result['complete'] and pixel(20, 20) == 'ff0000' and pixel(100, 20) == 'ffffff'
        assert [link['page'] for link in result['links']] == list(range(5720, 6200))[::1 if ascending else -1]


def compare_references():
    from io import BytesIO
    import json
    from pathlib import Path
    import subprocess
    import tempfile
    import pymupdf
    from pypdf import PdfReader
    from run import HERE, MODULE, document

    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp)/'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-Wall', '-Wextra', '-Werror', '-I', MODULE,
                        HERE/'probe.c', MODULE/'reader.c', '-o', probe, *flags.split(), '-lm'], check=True)
        total = 0
        for rotation in (0, 90, 180, 270):
            for unit in (1, 1.5):
                data = nested(document, fields=f'{CROP} /Rotate {rotation}', leaf=f'{BOXES} /UserUnit {unit}')
                header, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
                meta = json.loads(note)
                ref = PdfReader(BytesIO(data)).pages[0]
                for key in ('MediaBox', 'CropBox', 'ArtBox', 'TrimBox', 'BleedBox', 'Rotate', 'UserUnit'):
                    assert meta[key] == ref['/'+key], (key, meta, ref)
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    page = pdf[0]
                    assert meta['size'] == [page.rect.width, page.rect.height]
                    scale = 120 / max(page.rect.width, page.rect.height)
                    pix = page.get_pixmap(matrix=pymupdf.Matrix(scale, scale), alpha=False)
                    assert [pix.width, pix.height] == list(map(int, header.split()[3:5]))
                    assert pixels == pix.samples, (rotation, unit, sum(a != b for a, b in zip(pixels, pix.samples)))
                    total += pix.width*pix.height
        for ascending in (False, True):
            data = linked_index(document, 480, ascending=ascending)
            links = json.loads(subprocess.check_output([probe, '--links', '120'], input=data).split(b'\n', 2)[1])
            ref = PdfReader(BytesIO(data))
            order = {page.indirect_reference.idnum: i for i, page in enumerate(ref.pages)}
            expected = [order[n.get_object()['/Dest'][0].idnum] for n in ref.pages[0]['/Annots']]
            assert links['complete'] and len(expected) == 480
            assert [link['page'] for link in links['links']] == expected
        print(f'MuPDF matched {total} pixels and physical sizes. pypdf matched eight page layouts and 960 link targets.')


if __name__ == '__main__':
    compare_references()
