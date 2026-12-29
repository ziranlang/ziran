"""Logical page labels, including number-tree ranges and PDF alphabetic counters."""

CASES = [('D', 99, ['99', '100']), ('r', 39, ['xxxix', 'xl']), ('R', 1999, ['MCMXCIX', 'MM']),
         ('a', 26, ['z', 'aa']), ('A', 27, ['AA', 'BB']), ('A', 52, ['ZZ', 'AAA'])]


def fixture(document, spec, extra=()):
    return document('10 10 20 20 re f', catalog='/PageLabels '+spec if spec else '', extra=extra)


def single(fields):
    return '<< /Nums [0 << '+fields+' >>] >>'


def compare_labels(document, read, check):
    def labels(spec, extra=()):
        pdf = fixture(document, spec, extra)
        first, pixel = read(pdf, label=True)
        assert pixel(20, 20) == '000000'
        return [first, read(pdf, 1, label=True)[0]]

    leaves = [b'<< /Limits [0 0] /Nums [0 10 0 R] >>', b'<< /Limits [1 1] /Nums [1 << /S /D /P (B-) >>] >>',
              b'<< /Type /PageLabel /S /r >>']
    check('Catalog/PageLabels', [labels(''), labels('<< /Kids [8 0 R 9 0 R] >>', leaves)],
          [['1', '2'], ['i', 'B-1']])
    check('PageLabel/S', [labels(single(f'/S /{style} /St {start}')) for style, start, _ in CASES],
          [expected for _, _, expected in CASES])
    check('PageLabel/P', [labels(single('/P <FEFF00D1002D> /S /D')), labels(single('/P (Cover)'))],
          [['Ñ-1', 'Ñ-2'], ['Cover', 'Cover']])
    check('PageLabel/St', [labels(single('/S /D '+st)) for st in ('', '/St 14', '/St 0')],
          [['1', '2'], ['14', '15'], [None, None]])
    check('PageLabel/Type', [labels(single('/S /R /Type /'+t)) for t in ('PageLabel', 'Page')],
          [['I', 'II'], [None, None]])
    assert labels('<< /Kids [8 0 R] >>', leaves[:1]+[b'null', leaves[2]]) == ['i', 'ii']
    assert labels(single('')) == ['', '']
    for spec in ('<< /Nums [1 <<>>] >>', '<< /Nums [0] >>', '<< /Nums [0 <<>> 0 <<>>] >>',
                 single('/S /X'), single('/P 8 1 R'), single('/S /A /St 2147483647'), single('/S /R /St 5000000')):
        assert labels(spec) == [None, None], spec
    assert labels('8 0 R', [b'<< /Limits [0 0] /Kids [8 0 R] >>']) == [None, None]


if __name__ == '__main__':
    from io import BytesIO
    from pypdf import PdfReader
    from run import document
    for style, start, expected in CASES:
        pdf = fixture(document, single(f'/S /{style} /St {start}'))
        actual = PdfReader(BytesIO(pdf)).page_labels
        assert actual == expected, (style, actual, expected)
    print('pypdf confirmed 12 decimal, Roman and alphabetic page labels')
