"""Link targets are page indices and PDF operands, never executable actions."""
import subprocess


BASE = '/URI << /Base (https://pdfa.org/) >>'
URI = '/A << /Type /Action /S /URI /URI (guide) >>'
GOTO = '/A << /Type /Action /S /GoTo /D [3 0 R /Fit] >>'
TREE = '/Names << /Dests << /Kids [9 0 R 10 0 R] >> >>'
LEAVES = [b'<< /Limits [(A) (A)] /Names [(A) [4 0 R /Fit]] >>',
          b'<< /Limits [(B) (B)] /Names [(B) 11 0 R] >>', b'<< /D [3 0 R /FitB] >>']


def fixture(document, target, catalog='', extra=()):
    note = f'<< /Type /Annot /Subtype /Link /Rect [10 10 30 30] /Border [0 0 0] {target} >>'
    return document('10 10 20 20 re f', attributes='/Annots [8 0 R]', catalog=catalog, extra=[note.encode(), *extra])


def compare_links(document, read, check):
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
    reader = PdfReader(BytesIO(fixture(document, '/Dest (B)', TREE, LEAVES)))
    dest = reader.named_destinations['B']
    assert reader.get_destination_page_number(dest) == 1 and dest.typ == '/FitB'
    listing = subprocess.check_output(['pdfinfo', '-url', '-'], input=fixture(document, URI, BASE), timeout=10)
    assert b'https://pdfa.org/guide' in listing, listing
    print('pypdf verified the named page and fit. Poppler confirmed the URI with its base.')
