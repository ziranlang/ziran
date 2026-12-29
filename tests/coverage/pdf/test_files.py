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

    # Objects 10..12 are the structure root, a section and a leaf.
    # An unrelated page or an unused resource must not publish the leaf's files.
    objr = '<< /Type /OBJR /Pg 4 0 R /Obj 13 0 R >>'
    tagged = '/Span << /MCID 0 >> BDC 10 10 20 20 re f EMC'
    def structure(*, root_af='', section_af='', leaf_af=link, root_k='[11 0 R]', parent='11 0 R',
                  section_k='12 0 R', section_parent='10 0 R', role='/Span', marks=tagged, obj='', ref=objr, key=3,
                  complete=True, replacement='', text=''):
        attrs, resources = '/StructParents 3', ''
        owner = '12 0 R' if obj else '[12 0 R]'
        root = f'<< /Type /StructTreeRoot /K {root_k} /ParentTree << /Nums [3 {owner}] >> {root_af} >>'
        section = f'<< /Type /StructElem /S /Sect /P {section_parent} /K {section_k} {section_af} {replacement} >>'
        leaf = f'<< /Type /StructElem /S {role} /P {parent} /Pg 4 0 R /K {ref if obj else 0} {leaf_af} >>'
        extra = [('<< '+SPEC+' >>').encode(), stream(EMBEDDED, 'hello'), root.encode(), section.encode(), leaf.encode()]
        if obj:
            attrs = ''
            field = f' /StructParent {key}'
            if obj == 'Annot':
                attrs = '/Annots [13 0 R]'
                extra.append(('<< /Type /Annot /Subtype /Text /Rect [0 0 5 5]'+field+' >>').encode())
                marks = '10 10 20 20 re f'
            else:
                dictionary = {'Image': gray, 'ImageMask': image+'/ImageMask true /BitsPerComponent 1 '}.get(obj, form)
                extra.append(stream(dictionary+field, paint if dictionary == form else '\0'))
                if obj in ('PrinterMark', 'TrapNet'):
                    detail = '/MN /Registration' if obj == 'PrinterMark' else '/LastModified (D:20240101)'
                    extra.append((f'<< /Type /Annot /Subtype /{obj} {detail} /Rect [10 10 30 30] '
                                  '/F 4 /AP << /N 13 0 R >> >>').encode())
                    attrs, marks = '/Annots [14 0 R]', ''
                else:
                    resources, marks = '/XObject << /Mark 13 0 R >>', invoke
        catalog = '/Version /2.0 /StructTreeRoot 10 0 R /MarkInfo << /Marked true >>'
        if '/Hidden BDC' in marks:
            resources = '/Properties << /Hidden 13 0 R >>'
            extra.append(b'<< /Type /OCG /Name (Hidden) >>')
            catalog += ' /OCProperties << /OCGs [13 0 R] /D << /OFF [13 0 R] >> >>'
        data = document(marks, catalog=catalog,
                        attributes=attrs, resources=resources, extra=extra)
        result, pixel = read(data, files=True)
        assert result['complete'] == complete and pixel(20, 20) == '000000', result
        if replacement:
            assert read(data)[3] == text
        return [(f['source'], f['structureNumber'], f['structureGeneration'], f['filename']) for f in result['files']]

    root_file, section_file, leaf_file = [('structureRoot' if n == 10 else 'structureElement', n, 0, 'notes.txt')
                                          for n in (10, 11, 12)]
    check('StructTreeRoot/AF', [structure(root_af=af, leaf_af='') for af in ('', link)], [[], [root_file]])
    check('StructElem/AF', [structure(leaf_af=af) for af in ('', link)], [[], [leaf_file]])
    for feature, change in [('StructTreeRoot/K', dict(root_k='12 0 R')), ('StructElem/P', dict(parent='10 0 R')),
                            ('StructElem/S', dict(role='42')), ('ArrayOfStructElem/*', dict(root_k='[11 1 R]'))]:
        check(feature, [structure(), structure(**change, complete=False)], [[leaf_file], []])
    assert structure(marks=tagged+' '+tagged, section_af=link, root_af=link, replacement='/ActualText (Section)',
                     text='Section') == [root_file, section_file, leaf_file]
    assert structure(marks='/Span << /ActualText (Inline) >> BDC '+tagged+' EMC', replacement='/ActualText (Section)',
                     text='Inline') == [leaf_file]
    assert structure(marks='10 10 20 20 re f') == []
    assert structure(marks='/OC /Hidden BDC '+tagged+' EMC 10 10 20 20 re f') == []
    assert structure(marks=tagged.replace('MCID 0', 'MCID 1'), complete=False) == []
    assert structure(parent='12 0 R', complete=False) == []
    assert structure(section_parent='11 0 R', section_k='[12 0 R 11 0 R]', complete=False) == []
    assert structure(leaf_af='/AF [8 1 R]', complete=False) == []
    for field, old, new in [('Type', '/OBJR', '/MCR'), ('Pg', '4 0 R', '3 0 R'), ('Obj', '13 0 R', '13 1 R')]:
        check('ObjectReference/'+field, [structure(obj='Annot'), structure(obj='Annot', ref=objr.replace(old, new),
                                                                          complete=False)], [[leaf_file], []])
    for obj in ('Image', 'ImageMask', 'FormType1', 'FormPrinterMark', 'FormTrapNet'):
        kind = obj.removeprefix('Form')
        check('XObject'+obj+'/StructParent', [structure(obj=kind), structure(obj=kind, key=4, complete=False)],
              [[leaf_file], []])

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
