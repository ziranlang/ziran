"""Page-scoped file discovery and independent Poppler attachment listings."""
import subprocess
import tempfile
from operators import stream


SPEC = ('/Type /Filespec /F (notes.txt) /UF <FEFF004E006F007400650073002E007400780074> '
        '/Desc (Review) /AFRelationship /Data /EF << /F 9 0 R /UF 9 0 R >>')
PARAMS = ('/Size 5 /CreationDate (D:20200301) /ModDate (D:20210301) '
          '/CheckSum <5d41402abc4b2a76b9719d911017c592>')
EMBEDDED = '/Type /EmbeddedFile /Subtype /text#2Fplain /DL 5 /Params << '+PARAMS+' >>'
TREE = '/Names << /EmbeddedFiles << /Kids [12 0 R] >> >>'
LEAF = '<< /Limits [(English) (English)] /Names [(English) 8 0 R] >>'


def page(document, *, spec=SPEC, embedded=EMBEDDED, catalog='', attributes='', leaf=LEAF,
         content='hello', attachment=None):
    note = f'<< /Type /Annot /Subtype /FileAttachment /Rect [10 10 30 30] /FS {attachment} >>'
    if attachment is not None:
        attributes += ' /Annots [13 0 R]'
    extra = [('<< '+spec+' >>').encode(), stream(embedded, content),
             b'<< /Type /Filespec /F (index.csv) /AFRelationship /Source /EF << /F 11 0 R >> >>',
             stream('/Type /EmbeddedFile /Subtype /text#2Fcsv /Params << /ModDate (D:20200101) >>', 'a,b'),
             leaf.encode(), note.encode() if attachment else b'null']
    return document('10 10 20 20 re f', catalog='/Version /2.0 '+catalog, attributes=attributes, extra=extra)


def compare_files(document, read, check):
    form = '/Type /XObject /Subtype /Form /BBox [0 0 1 1] '
    image = '/Type /XObject /Subtype /Image /Width 1 /Height 1 '
    gray = image+'/BitsPerComponent 8 /ColorSpace /DeviceGray '
    paint = '0 0 1 1 re f'
    invoke = '20 0 0 20 10 10 cm /Mark Do /Mark Do'
    link = '/AF [8 0 R]'

    def graphics(objects, mark=10, commands=invoke, attributes='', catalog='', color='000000'):
        data = document(commands, catalog='/Version /2.0 '+catalog, attributes=attributes,
                        resources=f'/XObject << /Mark {mark} 0 R >>',
                        extra=[('<< '+SPEC+' >>').encode(), stream(EMBEDDED, 'hello'), *objects])
        metadata, pixel = read(data, files=True)
        assert metadata['complete'] and pixel(20, 20) == color and pixel(35, 20) == 'ffffff'
        return [(f['source'], f['xobjectNumber'], f['xobjectGeneration'], f['filename'])
                for f in metadata['files']]

    owner = ('xobject', 10, 0, 'notes.txt')
    for model, dictionary, content in [('FormType1', form, paint), ('Image', gray, '\0'),
                                       ('ImageMask', image+'/ImageMask true /BitsPerComponent 1 ', '\0')]:
        check('XObject'+model+'/AF', [graphics([stream(dictionary+af, content)]) for af in ('', link)],
              [[], [owner]])
    check('XObjectImageSoftMask/AF', [graphics([stream(gray+af, '\xff'), stream(gray+'/SMask 10 0 R', '\0')], 11)
                                      for af in ('', link)], [[], [owner]])
    for subtype, detail in [('PrinterMark', '/MN /Registration'), ('TrapNet', '/LastModified (D:20240101)')]:
        note = (f'<< /Type /Annot /Subtype /{subtype} {detail} /Rect [10 10 30 30] '
                '/F 4 /AP << /N 10 0 R >> >>').encode()
        check('XObjectForm'+subtype+'/AF', [graphics([stream(form+af, paint), note], commands='',
                                                    attributes='/Annots [11 0 R]') for af in ('', link)], [[], [owner]])
    inner = stream(form+link, paint)
    outer = stream(form+link+' /Resources << /XObject << /Inner 10 0 R >> >>', '/Inner Do /Inner Do')
    assert graphics([inner, outer], 11) == [('xobject', 11, 0, 'notes.txt'), owner]
    assert graphics([inner], commands='10 10 20 20 re f') == []
    assert graphics([stream(form+link+' /OC 11 0 R', paint), b'<< /Type /OCG /Name (Hidden) >>'],
                    catalog='/OCProperties << /OCGs [11 0 R] /D << /OFF [11 0 R] >> >>', color='ffffff') == []

    def inspect(**options):
        metadata, pixel = read(page(document, **options), files=True)
        assert pixel(20, 20) == '000000'
        return metadata

    def files(**options):
        result = inspect(**options)
        assert result['complete'], options
        return result['files']

    def names(**options):
        return [(f['source'], f['filename']) for f in files(**options)]

    check('Catalog/Names', [names(), names(catalog=TREE)], [[], [('nameTree', 'notes.txt')]])
    trees = [TREE, TREE.replace('/Kids [12 0 R]', '/Names [(Table) 10 0 R]')]
    check('Name/EmbeddedFiles', [[(f['key'], f['objectNumber']) for f in files(catalog=t)] for t in trees],
          [[('English', 8)], [('Table', 10)]])
    for key, field, source in [('Catalog/AF', 'catalog', 'document'), ('PageObject/AF', 'attributes', 'page')]:
        check(key, [names(**{field: value}) for value in ('', '/AF [8 0 R]')], [[], [(source, 'notes.txt')]])
    for key, arrays, expected in [('0', ['8 0 R', '10 0 R'], [[8], [10]]),
                                  ('*', ['8 0 R 10 0 R', '8 0 R 8 0 R'], [[8, 10], [8, 8]])]:
        check('ArrayOfAFFileSpecifications/'+key,
              [[f['objectNumber'] for f in files(attributes='/AF ['+refs+']')] for refs in arrays], expected)
    check('AnnotFileAttachment/FS', [names(attachment=ref) for ref in ('8 0 R', '10 0 R')],
          [[('attachment', 'notes.txt')], [('attachment', 'index.csv')]])
    for prefix, scope in [('', dict(attachment='8 0 R')), ('AF', dict(attributes='/AF [8 0 R]'))]:
        def entry(**options):
            return files(**scope, **options)[0]

        initial = entry()
        def vary(model, field, attribute, first, second, **changes):
            check(prefix+model+'/'+field, [initial[attribute], entry(**changes)[attribute]], [first, second])

        for field, attribute, old, new, first, second in [
                ('F', 'filename', '(notes.txt)', '(source.txt)', 'notes.txt', 'source.txt'),
                ('UF', 'unicodeName', '<FEFF004E006F007400650073002E007400780074>', '<FEFF004100F1>', 'Notes.txt', 'Añ'),
                ('Desc', 'description', '(Review)', '(Source)', 'Review', 'Source'),
                ('AFRelationship', 'relationship', '/Data', '/Alternative', 'Data', 'Alternative')]:
            vary('FileSpecification', field, attribute, first, second, spec=SPEC.replace(old, new))
        vary('FileSpecification', 'FS', 'fileSystem', '', 'URL', spec=SPEC+' /FS /URL')
        vary('FileSpecification', 'V', 'volatile', 0, 1, spec=SPEC+' /V true')
        vary('FileSpecification', 'EF', 'streamNumber', 9, 11, spec=SPEC.replace('9 0 R', '11 0 R'))
        for field in ('F', 'UF'):
            spec = SPEC.split(' /EF')[0]+' /EF << /'+field+' 11 0 R >>'
            check(prefix+'FileSpecEF/'+field, [entry(spec=spec.replace('11 0 R', ref))['mime']
                                                for ref in ('9 0 R', '11 0 R')], ['text/plain', 'text/csv'])
        for model, options in [('FileSpecification', dict(spec=SPEC.replace('/Filespec', '/Page'))),
                               ('EmbeddedFileStream', dict(embedded=EMBEDDED.replace('/EmbeddedFile', '/XObject')))]:
            check(prefix+model+'/Type', [inspect(**scope, **opts)['complete'] for opts in ({}, options)], [1, 0])
        vary('EmbeddedFileStream', 'Subtype', 'mime', 'text/plain', 'text/csv',
             embedded=EMBEDDED.replace('plain', 'csv'))
        vary('EmbeddedFileStream', 'Length', 'encodedLength', 5, 8, content='extended')
        vary('EmbeddedFileStream', 'DL', 'decodedLength', 5, -1, embedded=EMBEDDED.replace('/DL 5', ''))
        vary('EmbeddedFileStream', 'Params', 'size', 5, -1, embedded=EMBEDDED.split(' /Params')[0])
        for field, attribute, old, new, first, second in [
                ('Size', 'size', '/Size 5', '/Size 8', 5, 8),
                ('CreationDate', 'created', 'D:20200301', 'D:20200302', 'D:20200301', 'D:20200302'),
                ('ModDate', 'modified', 'D:20210301', 'D:20210302', 'D:20210301', 'D:20210302'),
                ('CheckSum', 'checksum', '5d41402abc4b2a76b9719d911017c592', '000102030405060708090a0b0c0d0e0f',
                 '5d41402abc4b2a76b9719d911017c592', '000102030405060708090a0b0c0d0e0f')]:
            vary('EmbeddedFileParameter', field, attribute, first, second, embedded=EMBEDDED.replace(old, new))
    for options in [dict(leaf='<< /Kids [12 0 R] >>'), dict(leaf='<< /Names [(dangling)] >>'),
                    dict(spec=SPEC.replace('9 0 R', '9 1 R')), dict(spec=SPEC.replace('/UF 9', '/UF 11'))]:
        assert inspect(catalog=TREE, **options)['complete'] == 0, options
    assert inspect(attributes='/AF [8 0 R 8 1 R]')['complete'] == 0
    repeated = inspect(attributes='/AF ['+'8 0 R '*1025+']')
    assert not repeated['complete'] and len(repeated['files']) == 1024
    external = files(attributes='/AF [8 0 R]', spec='/Type /Filespec /FS /URL /F (https://pdfa.org/) /AFRelationship /Source')
    assert external[0]['filename'] == 'https://pdfa.org/' and external[0]['streamNumber'] == 0
    assert names(catalog=TREE+' /AF [8 0 R]', attributes='/AF [8 0 R]', attachment='8 0 R') == [
        (scope, 'notes.txt') for scope in ('nameTree', 'document', 'page', 'attachment')]


if __name__ == '__main__':
    from run import document
    for scope in [dict(catalog=TREE), dict(attachment='8 0 R')]:
        with tempfile.NamedTemporaryFile(suffix='.pdf') as fixture:
            fixture.write(page(document, **scope))
            fixture.flush()
            listing = subprocess.check_output(['pdfdetach', '-list', fixture.name], timeout=10)
        assert listing.splitlines() == [b'1 embedded files', b'1: Notes.txt'], listing
    print('Poppler listed both the name-tree and annotation attachment')
