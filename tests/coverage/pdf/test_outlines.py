"""Document bookmarks in reading order, including initially hidden descendants."""


TREE = [
    '/Type /Outlines /First 9 0 R /Last 11 0 R /Count 3',
    '/Title (Start) /Parent 8 0 R /First 10 0 R /Last 10 0 R /Count 1 /Next 11 0 R /Dest [4 0 R /Fit]',
    '/Title <FEFF00430061006600E9> /Parent 9 0 R /F 3 /C [1 0.5 0] /SE 12 0 R /Dest [3 0 R /XYZ null 36 1]',
    '/Title (End) /Parent 8 0 R /Prev 9 0 R /A << /Type /Action /S /GoTo /D [3 0 R /Fit] >>',
    '/Type /StructElem /S /H1 /P 13 0 R /Pg 3 0 R',
    '/Type /StructTreeRoot /K 12 0 R',
]


def bookmarks(document, *changes, catalog='/Outlines 8 0 R', page_ref='4 0 R'):
    objects = TREE.copy()
    for number, old, new in changes:
        assert old in objects[number-8]
        objects[number-8] = objects[number-8].replace(old, new)
    return document('1 0 0 rg 10 10 20 20 re f', catalog=catalog+' /StructTreeRoot 13 0 R',
                    kids=page_ref+' 3 0 R', extra=[f'<< {obj} >>'.encode() for obj in objects])


THREADS = [
    '/Type /Thread /F 9 0 R /I << /Title <FEFF00430061006600E9> /Author (Ana) >> /Metadata 14 0 R',
    '/Type /Bead /T 8 0 R /N 10 0 R /V 11 0 R /P 4 0 R /R [10 10 30 30]',
    '/Type /Bead /T 8 0 R /N 11 0 R /V 9 0 R /P 15 0 R /R [2 4 12 16]',
    '/N 9 0 R /V 10 0 R /P 4 0 R /R [40 20 60 35]',
    '/F 13 0 R /I << /Title (Sidebar) >>',
    '/T 12 0 R /N 13 0 R /V 13 0 R /P 4 0 R /R [70 10 90 30]',
]


def articles(document, *changes, catalog='/Threads [8 0 R 12 0 R]', order='/B [11 0 R 13 0 R 9 0 R]'):
    from operators import stream
    objects = THREADS.copy()
    for number, old, new in changes:
        assert old in objects[number-8]
        objects[number-8] = objects[number-8].replace(old, new)
    extra = [f'<< {obj} >>'.encode() for obj in objects]
    extra += [stream('/Type /Metadata /Subtype /XML', '<x:xmpmeta xmlns:x="adobe:ns:meta/"/>'),
              b'<< /Type /Page /Parent 2 0 R /B [10 0 R] /Contents 6 0 R >>']
    return document('1 0 0 rg 10 10 20 20 re f', kids='4 0 R 15 0 R', catalog='/Version /2.0 '+catalog,
                    attributes=order, extra=extra)


def article_ring(count, thread=8):
    regions = [f'<< /F {thread+1} 0 R >>'.encode()]
    for i in range(count):
        owner = f'/T {thread} 0 R' if not i else ''
        prev, following = thread+1+(i-1)%count, thread+1+(i+1)%count
        x, y = i%32, i//32
        regions.append((f'<< {owner} /V {prev} 0 R /N {following} 0 R /P 4 0 R '
                        f'/R [{x} {y} {x+1} {y+1}] >>').encode())
    refs = ' '.join(f'{i} 0 R' for i in range(thread+count, thread, -1))
    return f'/Threads [{thread} 0 R]', f'/B [{refs}]', regions


def compare_articles(document, read, check):
    def inspect(*changes, page=0, **kwargs):
        result, pixel = read(articles(document, *changes, **kwargs), page=page, links='outlines')
        if not page:
            assert pixel(20, 20) == 'ff0000' and pixel(40, 40) == 'ffffff'
        assert result['complete'] and not result['items']
        return result['articlesComplete'], result['articles']

    def valid(*changes, **kwargs):
        complete, data = inspect(*changes, **kwargs)
        assert complete, data
        return data

    first, sidebar = valid()
    assert [b['object'][0] for b in first['beads']] == [9, 10, 11]
    assert [b['page'] for b in first['beads']] == [0, 1, 0]
    assert [b['pageOrder'] for b in valid(page=1)[0]['beads']] == [-1, 0, -1]
    assert sidebar['beads'] == [dict(object=[13, 0], page=0, pageOrder=1, rect=[70, 10, 90, 30])]
    check('Catalog/Threads', [len(valid(catalog='', order='')), len(valid(order='')), inspect(catalog='/Threads 8 0 R')[0]],
          [0, 2, 0])
    check('ArrayOfThreads/*', [[a['title'] for a in valid(catalog='/Threads ['+refs+']')]
                               for refs in ('8 0 R 12 0 R', '12 0 R 8 0 R')], [['Café', 'Sidebar'], ['Sidebar', 'Café']])
    check('PageObject/B', [[b['pageOrder'] for b in a['beads']] for a in (first, valid(order='')[0])],
          [[2, -1, 0], [-1, -1, -1]])
    check('ArrayOfBeads/*', [inspect(order='/B ['+refs+']')[0] for refs in
                             ('9 0 R 11 0 R 13 0 R', '9 1 R', '10 0 R', '9 0 R 9 0 R')], [1, 0, 0, 0])
    check('Thread/I', [(a['title'], a['author']) for a in (first, sidebar)], [('Café', 'Ana'), ('Sidebar', '')])
    check('Thread/Metadata', [first['metadata'], sidebar['metadata'], inspect((8, '14 0 R', '14 1 R'))[0]],
          [[14, 0], [0, 0], 0])
    rotated = valid((8, '/F 9 0 R', '/F 10 0 R'))[0]
    check('Thread/F', [b['object'][0] for b in rotated['beads']], [10, 11, 9])
    for number, model, entries in [
            (8, 'Thread', [('Type', '/Thread', '/Page')]),
            (9, 'BeadFirst', [('Type', '/Bead', '/Thread'), ('T', '8 0 R', '12 0 R'), ('N', '10 0 R', '11 0 R'),
                              ('V', '11 0 R', '10 0 R'), ('P', '4 0 R', '4 1 R')]),
            (10, 'Bead', [('Type', '/Bead', '/Thread'), ('T', '8 0 R', '12 0 R'), ('N', '11 0 R', '10 0 R'),
                          ('V', '9 0 R', '11 0 R'), ('P', '15 0 R', '8 0 R')])]:
        for key, old, new in entries:
            prefix = '/'+key+' '
            complete, retained = inspect((number, prefix+old, prefix+new), order='')
            check(model+'/'+key, [len(valid(order='')), complete, [a['title'] for a in retained]], [2, 0, ['Sidebar']])
    for i, model, rect in [(0, 'BeadFirst', [10, 10, 30, 30]), (1, 'Bead', [2, 4, 12, 16])]:
        old = '['+' '.join(map(str, rect))+']'
        changed = valid((9+i, old, '[30 20 1 2]'))[0]
        check(model+'/R', [a['beads'][i]['rect'] for a in (first, changed)], [rect, [1, 2, 30, 20]])
    assert valid(catalog='') == [first, sidebar]
    assert valid((10, '/T 8 0 R', ''), catalog='', page=1)[0]['title'] == 'Café'
    assert not inspect((9, '/T 8 0 R', ''))[0]
    assert not inspect((10, '[2 4 12 16]', '[1 2 1 4]'))[0]
    assert not inspect((11, '/N 9 0 R', '/N 10 0 R'))[0]
    assert not inspect((11, '/V 10 0 R', '/V 11 0 R'), catalog='', order='/B [11 0 R]')[0]
    assert inspect(catalog='', order='/B [10 0 R]') == (0, [])
    for n in (1024, 1025):
        catalog, order, objects = article_ring(n)
        data = document('', catalog=catalog, attributes=order if n == 1024 else '', extra=objects)
        result = read(data, links='outlines')[0]
        if n == 1024:
            assert result['articlesComplete']
            assert [b['pageOrder'] for b in result['articles'][0]['beads']] == list(reversed(range(n)))
        else:
            assert not result['articlesComplete'] and not result['articles']
    # Both regions hash to the same slot. The second identifies the article first.
    objects = [b'<< /F 9 0 R >>', b'<< /T 8 0 R /V 2057 0 R /N 2057 0 R /P 4 0 R /R [1 2 3 4] >>']
    objects.extend([b'null']*2047)
    objects.append(b'<< /V 9 0 R /N 9 0 R /P 4 0 R /R [2 3 4 5] >>')
    collision = read(document('', attributes='/B [2057 0 R 9 0 R]', extra=objects), links='outlines')[0]
    assert collision['articlesComplete'] and [b['pageOrder'] for b in collision['articles'][0]['beads']] == [1, 0]


def compare_outlines(document, read, check):
    compare_articles(document, read, check)

    def inspect(*changes, **kwargs):
        result, pixel = read(bookmarks(document, *changes, **kwargs), links='outlines')
        assert pixel(20, 20) == 'ff0000' and pixel(40, 40) == 'ffffff'
        return result

    def items(*changes, **kwargs):
        result = inspect(*changes, **kwargs)
        assert result['complete'], result
        return result['items']

    normal = items()
    assert [i['parent'] for i in normal] == [-1, 0, -1]
    assert [i['title'] for i in normal] == ['Start', 'Café', 'End']
    assert read(bookmarks(document), page=1, links='outlines')[0]['items'] == normal
    check('Catalog/Outlines', [len(items(catalog='')), len(normal), inspect(catalog='/Outlines 8 1 R')['complete']],
          [0, 3, 0])
    # A broken forward or back link stops traversal at the last verified row.
    for number, key, old, bad, retained in [
            (8, 'Type', '/Outlines', '/Pages', 0), (8, 'First', '9 0 R', '9 1 R', 0),
            (8, 'Last', '11 0 R', '9 0 R', 3), (8, 'Count', '3', '2', 3),
            (9, 'Parent', '8 0 R', '11 0 R', 0), (9, 'Next', '11 0 R', '9 0 R', 2),
            (11, 'Prev', '9 0 R', '10 0 R', 2), (9, 'First', '10 0 R', '10 1 R', 1),
            (9, 'Last', '10 0 R', '11 0 R', 2)]:
        prefix = '/'+key+' '
        broken = inspect((number, prefix+old, prefix+bad))
        check(('Outline/' if number == 8 else 'OutlineItem/')+key,
              [len(normal), broken['complete'], [i['title'] for i in broken['items']]],
              [3, 0, ['Start', 'Café', 'End'][:retained]])
    closed = items((8, '/Count 3', '/Count 2'), (9, '/Count 1', '/Count -1'))
    check('OutlineItem/Count', [(tree[0]['expanded'], [i['visible'] for i in tree]) for tree in (normal, closed)],
          [(1, [1, 1, 1]), (0, [1, 0, 1])])
    check('OutlineItem/Title', [normal[1]['title'], items((10, '<FEFF00430061006600E9>', '(Two)'))[1]['title']],
          ['Café', 'Two'])
    check('OutlineItem/C', [i['color'] for i in normal], ['#000000', '#ff8000', '#000000'])
    check('OutlineItem/F', [items((10, '/F 3', '/F '+str(f)))[1]['flags'] for f in range(4)], [0, 1, 2, 3])
    check('OutlineItem/SE', [normal[0]['structure'], normal[1]['structure'],
                             inspect((10, '12 0 R', '12 1 R'))['complete']], [[0, 0], [12, 0], 0])
    check('OutlineItem/Dest', [(a['page'], a['fit'], a['args']) for i in normal[:2] for a in i['actions']],
          [(0, 'Fit', []), (1, 'XYZ', [None, 36, 1])])
    chain = items((11, '/D [3 0 R /Fit]', '/D [3 0 R /Fit] /Next << /S /Named /N /PrevPage >>'))[2]['actions']
    check('OutlineItem/A', [(a['parent'], a['action'], a['page']) for a in chain], [(-1, 'GoTo', 1), (0, 'Named', 0)])
    for kind in ('Launch', 'JavaScript'):
        bad = inspect((11, '/GoTo', '/'+kind))
        assert not bad['complete'] and not bad['items'][2]['actions']
    for change in [(10, '/F 3', '/F 4'), (10, '[1 0.5 0]', '[1 2 0]'), (9, '/Count 1', '/Count 2'),
                   (9, '/Dest', '/A << /S /Named /N /NextPage >> /Dest'), (10, '/Title', '/Unknown')]:
        assert not inspect(change)['complete']
    # An indirect reference may have whitespace or comments, but R must end its token.
    assert items(page_ref='4 % comment\n 0 R') == normal
    assert read(bookmarks(document, page_ref='4 0 Rx'), links='outlines') is None
    for n in (32, 33):
        nodes = [f'<< /First 9 0 R /Last 9 0 R /Count {n} >>'.encode()]
        for i in range(n):
            child = f'/First {10+i} 0 R /Last {10+i} 0 R /Count {n-i-1}' if i+1 < n else ''
            nodes.append(f'<< /Parent {8+i} 0 R /Title ({i}) {child} >>'.encode())
        result = read(document('', catalog='/Outlines 8 0 R', extra=nodes), links='outlines')[0]
        assert result['complete'] == (n == 32) and len(result['items']) == 32

    def wide(keys, names=''):
        n = len(keys)
        objects = [f'<< /First 9 0 R /Last {8+n} 0 R /Count {n} >>'.encode()]
        for i, key in enumerate(keys):
            prev = f'/Prev {8+i} 0 R' if i else ''
            following = f'/Next {10+i} 0 R' if i+1 < n else ''
            dest = f'/Dest ({key})' if key else ''
            objects.append(f'<< /Parent 8 0 R /Title ({i}) {prev} {following} {dest} >>'.encode())
        catalog = '/Outlines 8 0 R /Names << /Dests << /Names ['+names+'] >> >>'
        return read(document('', catalog=catalog, extra=objects), links='outlines')[0]

    for n in (1024, 1025):
        result = wide(['']*n)
        assert result['complete'] == (n == 1024) and len(result['items']) == 1024
    pairs = ' '.join(f'(k{i:02}) [{4-i%2} 0 R /Fit]' for i in range(64))
    for order in (range(64), reversed(range(64))):
        indices = list(order)
        result = wide([f'k{i:02}' for i in indices], pairs)
        assert result['complete'] and [i['actions'][0]['page'] for i in result['items']] == [i%2 for i in indices]
    # A duplicate must retain its first match. A missing key or malformed tail
    # must not invalidate a later lookup in the already verified prefix.
    result = wide(['k00', 'k63', 'k20a', 'k64', 'k63', 'k04'], pairs+' (k63) [4 0 R /Fit] 17 null')
    assert not result['complete']
    assert [[a['page'] for a in i['actions']] for i in result['items']] == [[0], [1], [], [], [1], [0]]


if __name__ == '__main__':
    from io import BytesIO
    from pypdf import PdfReader
    import pymupdf
    from run import document
    data = articles(document)
    pdf = PdfReader(BytesIO(data))
    thread, sidebar = [entry.get_object() for entry in pdf.threads]
    assert thread['/I']['/Title'] == 'Café' and thread['/I']['/Author'] == 'Ana'
    assert thread['/Metadata']['/Subtype'] == '/XML'
    region = thread['/F']
    for ref, page, rect in [(9, 0, [10, 10, 30, 30]), (10, 1, [2, 4, 12, 16]), (11, 0, [40, 20, 60, 35])]:
        assert region.indirect_reference.idnum == ref and region['/R'] == rect
        assert pdf.get_page_number(region['/P']) == page
        assert region['/N']['/V'].indirect_reference.idnum == ref
        region = region['/N']
    assert region.indirect_reference.idnum == 9 and sidebar['/F']['/N'].indirect_reference.idnum == 13
    assert [[b.idnum for b in p['/B']] for p in pdf.pages] == [[11, 13, 9], [10]]
    with pymupdf.open(stream=bytes(data), filetype='pdf') as doc:
        assert doc[0].get_pixmap().samples == b''.join(b'\xff\x00\x00' if 10 <= x < 30 and 10 <= y < 30
                                                    else b'\xff'*3 for y in reversed(range(80)) for x in range(120))
    print('pypdf verified circular articles and both page orders. MuPDF matched the article raster.')
    for closed in (False, True):
        changes = [(8, '/Count 3', '/Count 2'), (9, '/Count 1', '/Count -1')] if closed else []
        data = bookmarks(document, *changes)
        pdf = PdfReader(BytesIO(data))
        first, children, last = pdf.outline
        assert [(i.title, pdf.get_destination_page_number(i)) for i in (first, children[0], last)] == [
            ('Start', 0), ('Café', 1), ('End', 1)]
        with pymupdf.open(stream=bytes(data), filetype='pdf') as doc:
            assert doc.get_toc() == [[1, 'Start', 1], [2, 'Café', 2], [1, 'End', 2]]
            toc = doc.get_toc(simple=False)
            assert toc[0][3]['collapse'] == closed
            assert toc[1][3]['bold'] and toc[1][3]['italic'] and tuple(toc[1][3]['color']) == (1, 0.5, 0)
            assert doc[0].get_pixmap().samples == b''.join(b'\xff\x00\x00' if 10 <= x < 30 and 10 <= y < 30
                                                        else b'\xff'*3 for y in reversed(range(80)) for x in range(120))
    print('pypdf and MuPDF matched bookmark trees and destinations. MuPDF matched styles, expansion and rasters.')
