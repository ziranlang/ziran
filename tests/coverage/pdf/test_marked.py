"""ActualText changes extracted strings without changing glyphs or advances."""
import subprocess
from operators import stream


TEXT = 'BT /F1 14 Tf 8 30 Td [(A) -20 (B)] TJ ET'
TAG = '/Span << /MCID 1 >> BDC '+TEXT+' EMC'
MCR = '<< /Type /MCR /Pg 4 0 R /MCID 1 >>'
FORM = '/Type /XObject /Subtype /Form /BBox [0 0 120 80] /Resources << /Font << /F1 7 0 R >> >> '


def tagged(document, *, catalog='/StructTreeRoot 8 0 R', root='StructTreeRoot', parent_tree='9 0 R',
           key=7, parents='null 10 0 R', kind='StructElem', pg='4 0 R', kids='1', actual='(Letters)',
           marks=TAG, form='', form_key=7):
    root_dict = f'<< /Type /{root} /K [10 0 R] /ParentTree {parent_tree} >>'
    tree = f'<< /Nums [7 [{parents}]] >>'
    element = f'<< /Type /{kind} /S /Span /P 8 0 R /Pg {pg} /K {kids} /ActualText {actual} >>'
    extra = [root_dict.encode(), tree.encode(), element.encode()]
    attrs, resources = f'/StructParents {key}', ''
    if form:
        extra.append(stream(FORM+f'/StructParents {form_key}', marks))
        attrs = ''
        if form == 'Type1':
            resources = '/XObject << /Fm 11 0 R >>'
            marks = '/Fm Do'
        else:
            detail = '/MN /Registration' if form == 'PrinterMark' else '/LastModified (D:20240101)'
            extra.append((f'<< /Type /Annot /Subtype /{form} {detail} /Rect [0 0 120 80] '
                          '/F 4 /AP << /N 11 0 R >> >>').encode())
            attrs, marks = '/Annots [12 0 R]', ''
    return document(marks, attributes=attrs, resources=resources, extra=extra, catalog=catalog+' /MarkInfo << /Marked true >>')


def compare_marked(document, read, check):
    def observe(pdf):
        _, _, _, text, pixel = read(pdf)
        return text, bytes.fromhex(''.join(pixel(x, y) for y in range(80) for x in range(120)))

    original, raster = observe(document(TEXT))
    assert original == 'AB' and min(raster) == 0

    def extracted(**options):
        text, painted = observe(tagged(document, **options))
        assert painted == raster, options
        return text

    for feature, field, invalid in [('Catalog/StructTreeRoot', 'catalog', ''),
                                    ('StructTreeRoot/Type', 'root', 'Page'),
                                    ('StructTreeRoot/ParentTree', 'parent_tree', '9 1 R'),
                                    ('PageObject/StructParents', 'key', 8),
                                    ('ArrayOfStructElemParentTree/*', 'parents', '10 0 R null'),
                                    ('StructElem/Type', 'kind', 'Page'), ('StructElem/Pg', 'pg', '3 0 R'),
                                    ('StructElem/K', 'kids', '0'), ('ArrayOfStructElemKids/*', 'kids', '[0 2]')]:
        valid = dict(kids='[0 1]') if invalid == '[0 2]' else {}
        check(feature, [extracted(**valid), extracted(**{field: invalid})], ['Letters', 'AB'])
    check('StructElem/ActualText', [extracted(actual=s) for s in ('(Letters)', '<FEFF03A9>', '()')],
          ['Letters', 'Ω', ''])
    for field, old, new in [('Type', '/MCR', '/OBJR'), ('Pg', '4 0 R', '3 0 R'), ('MCID', 'MCID 1', 'MCID 2')]:
        check('MarkedContentReference/'+field, [extracted(kids=k) for k in (MCR, MCR.replace(old, new))],
              ['Letters', 'AB'])
    reference = MCR.replace('>>', '/Stm 11 0 R >>')
    check('MarkedContentReference/Stm', [extracted(kids=k, form='Type1')
                                         for k in (reference, reference.replace('11 0 R', '5 0 R'))], ['Letters', 'AB'])
    for form in ('Type1', 'PrinterMark', 'TrapNet'):
        check('XObjectForm'+form+'/StructParents', [extracted(kids=reference, form=form, form_key=k)
                                                    for k in (7, 8)], ['Letters', 'AB'])
    assert extracted(parent_tree='<< /Kids [<< /Limits [7 7] /Nums [7 [null 10 0 R]] >>] >>') == 'Letters'
    assert extracted(parents='null 10 1 R') == 'AB'
    twice = TAG+' '+TAG.replace('MCID 1', 'MCID 0')
    repeated = tagged(document, marks=twice, parents='10 0 R 10 0 R', kids='[0 1]')
    assert observe(repeated) == ('Letters', observe(document(TEXT+' '+TEXT))[1])
    assert extracted(marks=TAG.replace('/MCID 1', '/MCID 1 /ActualText (Inline)')) == 'Inline'
    for prop, resources in [('<< /ActualText <FEFF00660069> >>', ''),
                            ('/Ligature', '/Properties << /Ligature << /ActualText (fi) >> >>')]:
        assert observe(document(f'/Span {prop} BDC {TEXT} EMC', resources=resources)) == ('fi', raster)
    outer = '/Span << /ActualText (outer) >> BDC '
    nested = 'q /Span BMC /Span << /ActualText (inner) >> BDC '+TEXT+' EMC EMC Q EMC '
    assert read(document(outer+nested+TEXT))[3] == 'outerAB'
    assert read(document(outer+'/Fm Do EMC '+TEXT, resources='/XObject << /Fm 8 0 R >>',
                         extra=[stream(FORM, TEXT)]))[3] == 'outerAB'
    assert read(document(outer+TEXT, contents='[5 0 R 8 0 R]', extra=[stream('', 'EMC '+TEXT)]))[3] == 'outerAB'
    assert read(document('/Span << /ActualText (shape) >> BDC 0 0 10 10 re f EMC'))[3] == 'shape'


if __name__ == '__main__':
    from run import document
    for prop, expected in [('(Letters)', 'Letters'), ('<FEFF03A9>', 'Ω'), ('()', '')]:
        pdf = document('/Span << /ActualText '+prop+' >> BDC '+TEXT+' EMC')
        result = subprocess.check_output(['pdftotext', '-f', '1', '-l', '1', '-', '-'], input=pdf, timeout=10)
        assert result.decode().strip() == expected, result
    print('Poppler confirmed plain, Unicode and empty ActualText extraction')
