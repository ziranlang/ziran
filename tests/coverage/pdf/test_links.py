"""Link targets are page indices and PDF operands, never executable actions."""
import subprocess


BASE = '/URI << /Base (https://pdfa.org/) >>'
URI = '/A << /Type /Action /S /URI /URI (guide) >>'
GOTO = '/A << /Type /Action /S /GoTo /D [3 0 R /Fit] >>'
NAMED = '/A << /Type /Action /S /Named /N /NextPage >>'
REMOTE = '/A << /Type /Action /S /GoToR /F (other.pdf) /D [9 /Fit] >>'
BRANCH = [b'<< /S /Named /N /LastPage /Next [10 0 R 11 0 R 10 0 R] >>',
          b'<< /S /Named /N /PrevPage /Next 12 0 R >>',
          b'<< /S /GoTo /D [3 0 R /Fit] >>', b'<< /S /URI /URI (appendix) >>']
TREE = '/Names << /Dests << /Kids [9 0 R 10 0 R] >> >>'
LEAVES = [b'<< /Limits [(A) (A)] /Names [(A) [4 0 R /Fit]] >>',
          b'<< /Limits [(B) (B)] /Names [(B) 11 0 R] >>', b'<< /D [3 0 R /FitB] >>']


def fixture(document, target, catalog='', extra=()):
    note = f'<< /Type /Annot /Subtype /Link /Rect [10 10 30 30] /Border [0 0 0] {target} >>'
    return document('10 10 20 20 re f', attributes='/Annots [8 0 R]', catalog=catalog, extra=[note.encode(), *extra])


EVENTS = [(False, 'O'), (False, 'C')] + [(True, key) for key in 'A E X D U PO PC PV PI'.split()]


def event_fixture(document, screen, key, target=3, *, fields=None, action=None):
    from operators import stream
    if fields is None:
        fields = '/A 10 0 R' if key == 'A' else '/AA 11 0 R'
    note = f'<< /Type /Annot /Subtype /Screen /Rect [10 10 30 30] /AP << /N 9 0 R >> {fields} >>'
    form = stream('/Type /XObject /Subtype /Form /BBox [0 0 10 10]', '1 0 0 rg 0 0 10 10 re f')
    target_action = action or f'<< /S /GoTo /D [{target} 0 R /Fit] >>'
    return document('' if screen else '1 0 0 rg 10 10 20 20 re f',
                    attributes='/Annots [8 0 R]' if screen else fields,
                    extra=[note.encode() if screen else b'null', form, target_action.encode(),
                           f'<< /{key} 10 0 R >>'.encode()])


def compare_events(document, read, check):
    def inspect(*args, **kwargs):
        data = event_fixture(document, *args, **kwargs)
        result, pixel = read(data, links='events')
        assert pixel(20, 20) == 'ff0000' and pixel(40, 40) == 'ffffff'
        return result['complete'], [(a['annotation'], a['trigger'], a['parent'], a['page']) for a in result['links']]

    for screen, key in EVENTS:
        owner = 0 if screen else -1
        model = 'AnnotScreen' if key == 'A' else 'AddActionScreenAnnotation' if screen else 'AddActionPageObject'
        check(model+'/'+key, [inspect(screen, key, target) for target in (3, 4)],
              [(1, [(owner, key, -1, page)]) for page in (1, 0)])
    for screen, model, key in [(False, 'PageObject', 'O'), (True, 'AnnotScreen', 'PV')]:
        check(model+'/AA', [inspect(screen, key, fields=f) for f in ('', '/AA 11 0 R', '/AA 11 1 R')],
              [(1, []), (1, [(0 if screen else -1, key, -1, 1)]), (0, [])])
        data = event_fixture(document, screen, key)
        result, pixel = read(data, links='events')
        assert result['complete'] and all(
            pixel(x, y) == ('ff0000' if 10 <= x < 30 and 10 <= y < 30 else 'ffffff')
            for y in range(80) for x in range(120))
        for options in [dict(page=1, links='events'), dict(links=True), dict(widgets='actions')]:
            assert read(data, **options)[0] == {'complete': 1, 'links': []}
        for unsafe in ('/JavaScript /JS (never)', '/Launch /F (never)', '/Rendition'):
            assert inspect(screen, key, action=f'<< /S {unsafe} >>') == (0, [])
    assert inspect(True, 'A', fields='/A << /S /Launch /F (never) >> /AA << /PV 10 0 R >>') == (
        0, [(0, 'PV', -1, 1)])
    assert inspect(True, 'A', fields='/A 10 0 R /AA << /Fo 10 0 R /O 10 0 R /U << /S /Named /N /NextPage >> >>',
                   action='<< /S /Named /N /LastPage /Next << /S /Named /N /PrevPage >> >>') == (
                       1, [(0, 'A', -1, 1), (0, 'A', 0, 0), (0, 'U', -1, 1)])
    assert inspect(False, 'O', fields='/AA << /O 10 0 R /C << /S /Named /N /FirstPage >> >>',
                   action='<< /S /Named /N /LastPage /Next 10 0 R >>') == (
                       0, [(-1, 'O', -1, 1), (-1, 'C', -1, 0)])


def embedded(route='', dest='[7 /Fit]', options=''):
    path = '/T '+route if route else ''
    return f'/A << /Type /Action /S /GoToE {path} /D {dest} {options} >>'


def portfolio(document):
    from operators import stream
    child = document('0 0 1 rg 0 0 120 80 re f')
    return fixture(document, embedded('<< /R /C /N (part.pdf) >>', '[1 /Fit]'),
                   '/Names << /EmbeddedFiles << /Names [(part.pdf) 9 0 R] >> >>',
                   [b'<< /Type /Filespec /F (part.pdf) /EF << /F 10 0 R >> >>',
                    stream('/Type /EmbeddedFile /Subtype /application#2Fpdf', child.decode('latin1'))])


def compare_embedded(link, rejected, inspect, check):
    parent = '<< /R /P >>'
    action = embedded(parent)
    for field, token, invalid in [('Type', '/Action', '/Page'), ('S', '/GoToE', '/Launch')]:
        check('ActionGoToE/'+field, [link(action)['action'], rejected(action.replace(token, invalid))],
              ['GoToE', True])
    check('ActionGoToE/F', [link(embedded(options='/F '+f))['filename'] for f in
                           ('(part.pdf)', '<< /Type /Filespec /F (a) /UF <FEFF00C1002E007000640066> >>')],
          ['part.pdf', 'Á.pdf'])
    check('ActionGoToE/T', [rejected(embedded()), link(action)['targetPath'][0]['relation'],
                            link(embedded(parent, options='/F (outer.pdf)'))['filename']], [True, 'P', 'outer.pdf'])
    targets = [link(embedded(parent, dest)) for dest in ('[7 /XYZ null 8 1]', '/A#20B', '<410042>')]
    check('ActionGoToE/D', [(a['page'], a['fit'], a['args'], a['keyType'], a['keyHex']) for a in targets],
          [(7, 'XYZ', [None, 8, 1], '', ''), (-1, '', [], 'name', '412042'), (-1, '', [], 'string', '410042')])
    check('ActionGoToE/NewWindow', [link(embedded(parent, options=v))['newWindow'] for v in
                                    ('', '/NewWindow true', '/NewWindow false')], [-1, 1, 0])
    chain = inspect(embedded(parent, options='/Next << /S /Named /N /PrevPage >>'))
    assert chain['complete']
    check('ActionGoToE/Next', [(a['action'], a['parent'], a['page']) for a in chain['links']],
          [('GoToE', -1, 7), ('Named', 0, 0)])
    for depth, model in enumerate(('Target', 'TargetEmbedded')):
        def steps(fields):
            route = f'<< {fields} >>'
            if depth:
                route = f'<< /R /P /T {route} >>'
            return link(embedded(route))['targetPath'][depth:]

        check(model+'/R', [steps(fields)[0]['relation'] for fields in ('/R /P', '/R /C /N (book)')], ['P', 'C'])
        check(model+'/N', [steps('/R /C /N '+name)[0]['nameHex'] for name in ('(a)', '<0041ff>')], ['61', '0041ff'])
        pages = [steps('/R /C /A 0 /P '+page)[0] for page in ('0', '<00ff>')]
        check(model+'/P', [(step['page'], step['pageKeyHex']) for step in pages], [(0, None), (-1, '00ff')])
        notes = [steps('/R /C /P 1 /A '+a)[0] for a in ('2', '<FEFF00C1>')]
        check(model+'/A', [(step['annotation'], step['annotationName']) for step in notes], [(2, None), (-1, 'Á')])
        check(model+'/T', [[step['relation'] for step in steps('/R /C /N (part) '+tail)]
                           for tail in ('', '/T << /R /P >>')], [['C'], ['C', 'P']])
    for fields in ('/R /C', '/R /Z', '/R /C /N /Bad', '/R /C /P 0', '/R /C /A 1', '/R /C /P -1 /A 0',
                   '/R /C /P 0 /A -1', '/R /C /N (a) /P 0 /A 1', '/R /P /T 9 1 R', '/R /P /N (part)'):
        assert rejected(embedded(f'<< {fields} >>')), fields
    assert rejected(embedded(parent, '[3 0 R /Fit]'))
    assert rejected(embedded(parent, options='/NewWindow 1'))
    assert rejected(embedded('9 0 R'), '', [b'<< /R /P /T 9 0 R >>'])
    for count in (32, 33):
        path = [f'<< /R /P /T {i+1} 0 R >>'.encode() for i in range(9, 9+count-1)] + [parent.encode()]
        assert rejected(embedded('9 0 R'), '', path) == (count > 32)
    unsafe = inspect(embedded(parent, options='/Next << /S /Launch /F (never) >>'))
    assert not unsafe['complete'] and [a['action'] for a in unsafe['links']] == ['GoToE']


def check_legacy_destinations(document, read):
    for ascending in (False, True):
        data = linked_index(document, 480, ascending=ascending, legacy=True)
        meta = read(data, links=True)[0]
        assert meta['complete'] and [a['page'] for a in meta['links']] == list(range(1020, 1500))[::1 if ascending else -1]
    # Escaped names share a key. Keep the first value and resolve references
    # lazily so a stale target does not prevent a later lookup from succeeding.
    entries = ' '.join(f'/k{i} [3 0 R /Fit]' for i in range(32))
    catalog = f'/Dests << {entries} /k#31 [4 0 R /Fit] /bad 9 1 R /last << /D [4 0 R /Fit] >> >>'
    keys = ['k0', 'k1', 'k#31', 'missing', 'bad', 'last', 'k31']
    notes = [f'<< /Subtype /Link /Rect [0 0 10 10] /Dest /{k} >>'.encode() for k in keys]
    refs = ' '.join(f'{8+i} 0 R' for i in range(len(notes)))
    data = document('', catalog=catalog, attributes=f'/Annots [{refs}]', extra=notes)
    meta = read(data, links=True)[0]
    assert not meta['complete']
    assert [(a['annotation'], a['page']) for a in meta['links']] == [(0, 1), (1, 1), (2, 1), (5, 0), (6, 1)]


def check_wide_leaves(document, read):
    for size, width in [(4200, 24), (8192, 24), (16384, 48)]:
        for ascending in (True, False):
            data = linked_index(document, 48, ascending=ascending, leaf_size=size, leaf_links=width)
            links = read(data, links=True)[0]
            assert links['complete'] and [a['page'] for a in links['links']] == list(range(1452, 1500))[::1 if ascending else -1]
    for ascending, size, width in ((False, 1024, 240), (True, 1024, 240), (False, 2048, 240),
                                   (False, 1280, 120), (True, 1280, 120), (False, 720, 30),
                                   (False, 800, 30), (True, 1024, 30), (False, 1024, 30)):
        data = linked_index(document, 480, ascending=ascending, leaf_size=size, leaf_links=width)
        links = read(data, links=True)[0]
        assert links['complete'] and [a['page'] for a in links['links']] == list(range(1020, 1500))[::1 if ascending else -1]


def check_range_order(document, read):
    # An overlapping child must lose to the first match. A later child can
    # still fill a gap, and malformed limits affect only searches reaching them.
    def leaf(k, page):
        return f'<< /Limits [(k{k:02}) (k{k:02})] /Names [(k{k:02}) [{page} 0 R /Fit]] >>'.encode()

    leaves = [leaf(k, 3) for k in range(0, 32, 2)] + [leaf(20, 4), leaf(19, 4), b'<< /Limits [17 23] >>']
    notes = [f'<< /Subtype /Link /Rect [0 0 10 10] /Dest (k{k:02}) >>'.encode() for k in (0, 30, 20, 19, 40, 4)]
    kids = ' '.join(f'{8+i} 0 R' for i in range(len(leaves)))
    refs = ' '.join(f'{8+len(leaves)+i} 0 R' for i in range(len(notes)))
    data = document('', catalog=f'/Names << /Dests << /Kids [{kids}] >> >>',
                    attributes=f'/Annots [{refs}]', extra=leaves+notes)
    meta = read(data, links=True)[0]
    assert not meta['complete']
    assert [(a['annotation'], a['page']) for a in meta['links']] == [(0, 1), (1, 1), (2, 1), (3, 0), (5, 1)]


def compare_links(document, read, check):
    compare_events(document, read, check)
    check_range_order(document, read)
    check_wide_leaves(document, read)
    check_legacy_destinations(document, read)

    def inspect(target, catalog='', extra=()):
        result, pixel = read(fixture(document, target, catalog, extra), links=True)
        assert pixel(20, 20) == '000000' and pixel(40, 40) == 'ffffff'
        return result

    def link(*args):
        data = inspect(*args)
        assert data['complete'] and len(data['links']) == 1, (args, data)
        return data['links'][0]

    def rejected(*args):
        data = inspect(*args)
        return not data['complete'] and not data['links']

    def direct(page, mode, values):
        operands = ' '.join('null' if v is None else str(v) for v in values)
        return link(f'/Dest [{page} 0 R /{mode} {operands}]')

    compare_embedded(link, rejected, inspect, check)
    metadata, pixel = read(portfolio(document), links=True)
    assert metadata['complete'] and pixel(20, 20) == '000000' and pixel(40, 40) == 'ffffff'
    target = metadata['links'][0]
    assert target['page'] == 1 and target['targetPath'][0]['nameHex'] == b'part.pdf'.hex()
    check('AnnotLink/Dest', [inspect('')['links'], direct(3, 'Fit', [])['page']], [[], 1])
    check('AnnotLink/A', [link(t)['page'] for t in (URI, GOTO)], [-1, 1])
    check('AnnotLink/H', [link(GOTO+h)['highlight'] for h in ('', ' /H /P', ' /H /N', ' /H /O')], list('IPNO'))
    for model, modes, values in [('Dest0Array', ['Fit', 'FitB'], []),
                                 ('Dest1Array', ['FitH', 'FitV', 'FitBH', 'FitBV'], [32]),
                                 ('DestXYZArray', ['XYZ'], [12, 38, 1.25]),
                                 ('Dest4Array', ['FitR'], [1, 2, 40, 50])]:
        check(model+'/0', [direct(p, modes[0], values)['page'] for p in (4, 3)], [0, 1])
        operands = ' '.join(map(str, values))
        check(model+'/1', [[direct(3, m, values)['fit'] for m in modes], rejected(f'/Dest [3 0 R /Bad {operands}]')],
              [modes, True])
        for index, value in enumerate(values):
            changed = values.copy()
            changed[index] = None if len(values) < 4 else value+0.5
            check(model+'/'+str(index+2), [direct(3, modes[0], v)['args'] for v in (values, changed)],
                  [values, changed])
    for kind, action in [('GoTo', GOTO), ('URI', URI)]:
        for field, token, wrong in [('Type', '/Action', '/Page'), ('S', '/S /'+kind, '/S /Unknown')]:
            check('Action'+kind+'/'+field, [rejected(action), rejected(action.replace(token, wrong))], [False, True])
    check('ActionGoTo/D', [link(GOTO.replace('3 0 R', p))['page'] for p in ('3 0 R', '4 0 R')], [1, 0])
    check('ActionURI/URI', [link(URI.replace('guide', u))['uri'] for u in ('guide', 'a%20b#x')], ['guide', 'a%20b#x'])
    check('ActionURI/IsMap', [link(URI.replace('>>', field+' >>'))['isMap'] for field in ('', '/IsMap true')], [0, 1])
    check('Catalog/URI', [link(URI, catalog)['base'] for catalog in ('', BASE)], ['', 'https://pdfa.org/'])
    check('URI/Base', [link(URI, BASE.replace('pdfa.org/', path))['base'] for path in ('pdfa.org/', 'pdfa.org/pdf/')],
          ['https://pdfa.org/', 'https://pdfa.org/pdf/'])
    legacy = '/Dests << /Start [4 0 R /Fit] /End [3 0 R /Fit] >>'
    check('Catalog/Dests', [rejected('/Dest /End'), link('/Dest /End', legacy)['page']], [True, 1])
    check('DestsMap/*', [link('/Dest /'+name, legacy)['page'] for name in ('Start', 'End')], [0, 1])
    check('Name/Dests', [link('/Dest ('+name+')', TREE, LEAVES)['page'] for name in 'AB'], [0, 1])
    check('DestDict/D', [link('/Dest (B)', TREE, LEAVES[:2]+[obj])['fit']
                         for obj in (LEAVES[-1], b'<< /D [3 0 R /Fit] >>')], ['FitB', 'Fit'])
    assert link('/Dest <410042>', '/Names << /Dests << /Names [(A) [4 0 R /Fit] <410042> [3 0 R /Fit]] >> >>')['page'] == 1
    assert rejected('/Dest (A)', '/Names << /Dests 9 0 R >>', [b'<< /Limits [(A) (A)] /Kids [9 0 R] >>'])
    assert rejected('/Dest [9 0 R /Fit]', '', [b'<< /Type /Page /Parent 2 0 R >>'])
    nested = document('10 10 20 20 re f', attributes='/Annots [8 0 R]', kids='4 0 R 9 0 R', extra=[
        b'<< /Type /Annot /Subtype /Link /Rect [0 0 10 10] /A 11 0 R >>',
        b'<< /Type /Pages /Parent 2 0 R /Kids [10 0 R] /Count 1 >>',
        b'<< /Type /Page /Parent 9 0 R >>', b'<< /S /GoTo /D [10 0 R /XYZ 0 null 0] >>'])
    nested_link = read(nested, links=True)[0]['links'][0]
    assert (nested_link['page'], nested_link['args']) == (1, [0, None, 0])
    for kind, action in [('Named', NAMED), ('GoToR', REMOTE)]:
        for field, token, wrong in [('Type', '/Action', '/Page'), ('S', '/S /'+kind, '/S /Unknown')]:
            check('Action'+kind+'/'+field, [rejected(action), rejected(action.replace(token, wrong))], [False, True])
    commands = ['FirstPage', 'LastPage', 'NextPage', 'PrevPage']
    check('ActionNamed/N', [link(NAMED.replace('NextPage', cmd))['page'] for cmd in commands], [0, 1, 1, 0])
    check('ActionGoToR/F', [link(REMOTE.replace('(other.pdf)', f))['filename'] for f in
                            ('(other.pdf)', '<< /Type /Filespec /F (a.pdf) /UF <FEFF00C1002E007000640066> >>')],
          ['other.pdf', 'Á.pdf'])
    remote = [link(REMOTE.replace('[9 /Fit]', dest)) for dest in ('[9 /Fit]', '[2 /XYZ null 7 1]', '/A#20B', '<410042>')]
    check('ActionGoToR/D', [(l['page'], l['fit'], l['args'], l['keyType'], l['keyHex']) for l in remote],
          [(9, 'Fit', [], '', ''), (2, 'XYZ', [None, 7, 1], '', ''), (-1, '', [], 'name', '412042'),
           (-1, '', [], 'string', '410042')])
    check('ActionGoToR/NewWindow', [link(REMOTE.replace('>>', v+' >>'))['newWindow'] for v in
                                    ('', '/NewWindow false', '/NewWindow true')], [-1, 0, 1])
    for kind, action, expected in [('Named', NAMED, 0), ('GoTo', GOTO, 0), ('GoToR', REMOTE, 0), ('URI', URI, 0)]:
        child = ' /Next << /S /Named /N /PrevPage >> >>'
        data = inspect(action.replace('>>', child))
        assert data['complete']
        check('Action'+kind+'/Next', [(a['parent'], a['action'], a['page']) for a in data['links']],
              [(-1, kind, {'Named': 1, 'GoTo': 1, 'GoToR': 9, 'URI': -1}[kind]), (0, 'Named', expected)])
    branch = inspect('/A 9 0 R', extra=BRANCH)
    assert branch['complete']
    check('ArrayOfActions/*', [(a['parent'], a['action'], a['page']) for a in branch['links']],
          [(-1, 'Named', 1), (0, 'Named', 0), (1, 'URI', -1), (0, 'GoTo', 1), (0, 'Named', 0), (4, 'URI', -1)])
    cycle = inspect('/A 9 0 R', extra=[b'<< /S /Named /N /FirstPage /Next 10 0 R >>',
                                     b'<< /S /Named /N /LastPage /Next 9 0 R >>'])
    assert not cycle['complete'] and [a['page'] for a in cycle['links']] == [0, 1]
    fan = inspect('/A 9 0 R', extra=[b'<< /S /Named /N /NextPage /Next ['+b'10 0 R '*1024+b'] >>', BRANCH[2]])
    assert not fan['complete'] and len(fan['links']) == 1024
    deep = inspect('/A 9 0 R', extra=[f'<< /S /Named /N /NextPage /Next {i+1} 0 R >>'.encode()
                                     for i in range(9, 41)]+[BRANCH[2]])
    assert not deep['complete'] and len(deep['links']) == 32
    assert rejected(REMOTE.replace('[9 /Fit]', '[3 0 R /Fit]'))
    assert rejected(REMOTE.replace('[9 /Fit]', '[-1 /Fit]'))
    assert rejected(NAMED.replace('NextPage', 'Unsupported'))
    chained = inspect(GOTO.replace('>>', '/Next << /S /Launch /F (never) >> >>'))
    assert not chained['complete'] and chained['links'][0]['page'] == 1
    for target in ('/Dest [3 1 R /Fit]', '/Dest [1 /Fit]', '/Dest [3 0 R /FitR 1 2 null 4]',
                   '/Dest [3 0 R /XYZ 0 0 -1]', '/Dest [3 0 R /Fit 0]', '/Dest [3 0 R /Fit] '+URI,
                   '/A << /S /URI /URI <410042> >>', '/A << /S /Launch /F (never) >>'):
        assert rejected(target), target


if __name__ == '__main__':
    from run import document
    from io import BytesIO
    from pypdf import PdfReader
    for screen, key in EVENTS:
        for target in (3, 4):
            data = event_fixture(document, screen, key, target)
            pdf = PdfReader(BytesIO(data))
            owner = pdf.pages[0]['/Annots'][0].get_object() if screen else pdf.pages[0]
            action = owner['/A'] if key == 'A' else owner['/AA']['/'+key]
            assert pdf.get_page_number(action['/D'][0].get_object()) == (1 if target == 3 else 0)
    for screen, key in [(True, 'PV'), (False, 'O')]:
        ppm = subprocess.check_output(['pdftoppm', '-singlefile', '-r', '72', '-'],
                                      input=event_fixture(document, screen, key, fields=f'/AA << /{key} 10 0 R >>'), timeout=10)
        assert ppm == b'P6\n120 80\n255\n' + b''.join(
            b'\xff\x00\x00' if 10 <= x < 30 and 10 <= y < 30 else b'\xff'*3
            for y in reversed(range(80)) for x in range(120))
    print('pypdf verified page and Screen event destinations. Poppler verified both rasters.')
    outer = PdfReader(BytesIO(portfolio(document)))
    goto = outer.pages[0]['/Annots'][0].get_object()['/A']
    assert goto['/S'] == '/GoToE' and goto['/T']['/R'] == '/C'
    child = PdfReader(BytesIO(outer.attachments[goto['/T']['/N']][0]))
    assert goto['/D'] == [1, '/Fit'] and child.pages[goto['/D'][0]].extract_text().strip() == 'Two'
    print('pypdf matched the embedded file key and destination page in a two-document portfolio.')
    reader = PdfReader(BytesIO(fixture(document, '/Dest (B)', TREE, LEAVES)))
    dest = reader.named_destinations['B']
    assert reader.get_destination_page_number(dest) == 1 and dest.typ == '/FitB'
    listing = subprocess.check_output(['pdfinfo', '-url', '-'], input=fixture(document, URI, BASE), timeout=10)
    assert b'https://pdfa.org/guide' in listing, listing
    actions = PdfReader(BytesIO(fixture(document, '/A 9 0 R', extra=BRANCH)))
    primary = actions.pages[0]['/Annots'][0].get_object()['/A']
    assert primary['/N'] == '/LastPage'
    assert [a.get_object()['/S'] for a in primary['/Next']] == ['/Named', '/GoTo', '/Named']
    assert primary['/Next'][0].get_object()['/Next']['/URI'] == 'appendix'
    print('pypdf verified the named page and fit. Poppler confirmed the URI with its base.')


def linked_index(document, links, pages=1500, ascending=False, screens=False, named=False, repeated=False, articles=False, branched=False, legacy=False, leaf_size=0, leaf_links=240):
    # The first page is an index. Follow distinct destinations in reverse order.
    leaves = [b'<< /Type /Page /Parent 2 0 R >>'] * (pages-2)
    targets = range(pages+6-links, pages+6)[::1 if ascending else -1]
    if repeated:
        targets = [pages+5]*links
    notes = [(f'<< /Type /Annot /Subtype /Link /Rect [{i%24*5} {i//24*5} {i%24*5+5} {i//24*5+5}] '
              f'/Border [0 0 0] /Dest [{target} 0 R /Fit] >>').encode() for i, target in enumerate(targets)]
    if screens:
        notes = [note.replace(b'/Link', b'/Screen').replace(b'/Dest', b'/A << /S /GoTo /D') + b' >>'
                 for note in notes]
    catalog = ''
    if legacy:
        entries = ' '.join(f'/p{target:05} [{target} 0 R /Fit]' for target in sorted(targets))
        catalog = f'/Dests << {entries} >>'
        notes = [note.replace(f'[{target} 0 R /Fit]'.encode(), f'/p{target:05}'.encode())
                 for note, target in zip(notes, targets)]
    if named or branched or leaf_size:
        entries = [f'(p{target:05}) [{target} 0 R /Fit]' for target in sorted(targets)]
        if branched or leaf_size:
            children = []
            width = leaf_links if leaf_size else 2
            for i in range(0, links, width):
                group = entries[i:i+width]
                if leaf_size:
                    # Include destinations referenced from other pages. Each
                    # leaf starts with names sorting before this page's links.
                    first = sorted(targets)[i]
                    group = [f'(p{first-1:05}-{n:05}) [4 0 R /Fit]' for n in range(leaf_size-len(group))] + group
                limits = ' '.join(pair.split()[0] for pair in (group[0], group[-1]))
                children.append(f'{pages+6+len(notes)} 0 R')
                notes.append(f'<< /Limits [{limits}] /Names [{" ".join(group)}] >>'.encode())
            catalog = f'/Names << /Dests << /Kids [{" ".join(children)}] >> >>'
        else:
            catalog = f'/Names << /Dests << /Names [{" ".join(entries)}] >> >>'
        notes = [note.replace(f'[{target} 0 R /Fit]'.encode(), f'(p{target:05})'.encode())
                 for note, target in zip(notes, targets)] + notes[links:]
    order = ''
    if articles:
        from test_outlines import article_ring
        catalog, order, regions = article_ring(links, pages+6+links)
        notes.extend(regions)
    kids = '4 0 R 3 0 R ' + ' '.join(f'{n} 0 R' for n in range(8, pages+6))
    refs = ' '.join(f'{pages+6+i} 0 R' for i in range(links))
    return document('1 0 0 rg 0 0 60 120 re f', attributes=f'/Annots [{refs}] {order}', kids=kids,
                    page_count=pages, catalog=catalog, media='0 0 120 120', extra=leaves+notes)
