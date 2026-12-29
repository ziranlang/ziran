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


SCHEMA = ('/Type /CollectionSchema /Cost << /Type /CollectionField /Subtype /N /N (Price) /O 2 /E true >> '
          '/Name << /Subtype /F /N (File) /O 1 >> /Tag << /Subtype /S /N (Topic) /V false >>')
SORT = '/Sort << /Type /CollectionSort /S [/Cost /Name] /A [false true] >>'
ITEM = ('/CI << /Type /CollectionItem /Tag (Proof) /Cost << /Type /CollectionSubitem /D 12.5 /P (USD) >> '
        '/When (D:20240229) >>')


def dense_portfolio(document, columns):
    schema = ' '.join(f'/key{i} << /Subtype /N /N (Column {i}) /O {i} >>' for i in range(columns))
    names = ' '.join(f'(file{row:03}) {9+row} 0 R' for row in range(256))
    extra = [stream('/Type /EmbeddedFile /Params << /Size 5 >>', 'hello')]
    for row in range(256):
        values = ' '.join(f'/key{i} {row*100+i}' for i in reversed(range(columns)))
        extra.append(f'<< /Type /Filespec /F (file{row:03}) /EF << /F 8 0 R >> /CI << {values} >> >>'.encode())
    catalog = f'/Names << /EmbeddedFiles << /Names [{names}] >> >> /Collection << /Schema << {schema} >> >>'
    return document('1 0 0 rg 0 0 60 120 re f', catalog=catalog, extra=extra, media='0 0 120 120')


def portfolio(document, schema=SCHEMA, sort=SORT, item=ITEM, settings='/Type /Collection /D (B) /View /T',
              names='(A) 8 0 R (B) 10 0 R', ref='12 0 R', folders=()):
    catalog = f'/Version /2.0 /Names << /EmbeddedFiles << /Names [{names}] >> >> /AF [8 0 R]'
    if ref:
        catalog += ' /Collection '+ref
    declaration = '/Schema 13 0 R' if schema else ''
    extra = [f'<< {SPEC} {item} >>'.encode(), stream(EMBEDDED, 'hello'),
             b'<< /Type /Filespec /F (data.csv) /EF << /F 11 0 R >> /CI << /Cost 2 /Tag (Table) >> >>',
             stream('/Type /EmbeddedFile /Params << /Size 3 >>', 'a,b'),
             f'<< {settings} {declaration} {sort} >>'.encode(), f'<< {schema} >>'.encode(), *folders]
    return document('10 10 20 20 re f', catalog=catalog, extra=extra)


FOLDERS = [b'<< /Type /Folder /ID 0 /Name (Root) /Child 15 0 R >>',
           b'<< /ID 8 /Name (Reports) /Parent 14 0 R /Child 16 0 R /Next 17 0 R /Desc (Annual) '
           b'/CreationDate (D:20240229) /ModDate (D:20250301083000Z) /CI << /Cost 5 /Tag (Draft) >> >>',
           b'<< /ID 21 /Name <FEFF004100F1> /Parent 15 0 R >>',
           b'<< /ID 4 /Name (Notes) /Parent 14 0 R >>']
FOLDER_NAMES = '(<21>same.txt) 8 0 R (<4>same.txt) 10 0 R'
COLORS = ['Background', 'CardBackground', 'CardBorder', 'PrimaryText', 'SecondaryText']
LAYOUT = ('/Folders 14 0 R /D (<4>same.txt) /Split << /Type /CollectionSplit /Direction /H /Position 37.5 >> '
          '/Colors << /Type /CollectionColors /Background [1 1 1] /CardBackground [.5 .25 0] '
          '/CardBorder [1 0 0] /PrimaryText [0 0 0] /SecondaryText [0 0 1] >>')


def compare_folders(document, read, check):
    def inspect(settings=LAYOUT, folders=FOLDERS, names=FOLDER_NAMES):
        meta, pixel = read(portfolio(document, settings=settings, folders=folders, names=names), files=True)
        assert meta['complete'] and len(meta['files']) == 3 and pixel(20, 20) == '000000'
        return meta['collection']

    def change(i, old, new):
        folders = FOLDERS.copy()
        assert old in folders[i]
        folders[i] = folders[i].replace(old, new)
        return inspect(folders=folders)

    c = inspect()
    assert c['complete'] and c['initialFile'] == 1
    check('Collection/Folders', [inspect('')['rowFolders'], c['rowFolders'], inspect('/Folders 14 1 R')['complete']],
          [[-1, -1], [2, 3], 0])
    check('CollectionFolder/Type', [change(0, b'/Type /Folder', t)['complete'] for t in
          (b'', b'/Type /Folder', b'/Type /Page')], [1, 1, 0])
    check('CollectionFolder/ID', [change(2, b'/ID 21', v)['rowFolders'][0] for v in
          (b'/ID 21', b'/ID 22', b'/ID 8')], [2, -1, -1])
    check('CollectionFolder/Name', [f['name'] for f in c['folders']], ['Root', 'Reports', 'Añ', 'Notes'])
    check('CollectionFolder/Parent', [f['parent'] for f in c['folders']], [-1, 0, 1, 0])
    check('CollectionFolder/Child', [[f['id'] for f in change(1, b'/Child 16 0 R', v)['folders']]
          for v in (b'', b'/Child 16 0 R')], [[0, 8, 4], [0, 8, 21, 4]])
    check('CollectionFolder/Next', [change(1, b'/Next 17 0 R', v)['rowFolders'] for v in
          (b'', b'/Next 17 0 R')], [[2, -1], [2, 3]])
    check('CollectionFolder/CI', [v['value'] for v in c['folders'][1]['cells']], ['Reports', 5, 'Draft'])
    for key, field, value in [('Desc', 'description', 'Annual'), ('CreationDate', 'created', '2024-02-29T00:00:00'),
                              ('ModDate', 'modified', '2025-03-01T08:30:00Z')]:
        check('CollectionFolder/'+key, [c['folders'][i][field] for i in (0, 1)], ['', value])
    for i, old, new in [(2, b'15 0 R', b'14 0 R'), (1, b'17 0 R', b'15 0 R'), (1, b'16 0 R', b'14 0 R'),
                        (1, b'20240229', b'20230229'), (3, b'/ID 4', b'/ID 0'), (0, b'15 0 R', b'15 1 R')]:
        assert not change(i, old, new)['complete']
    for tag in ['<222222222222>', '<21', '<>', '<-1>', '<72>']:
        bad = inspect(names=FOLDER_NAMES.replace('<21>', tag))
        assert not bad['complete'] and bad['rowFolders'] == [-1, 3]
    blank = inspect('')
    check('Collection/Colors', [blank['colors'], c['colors']], [['']*5, ['#ffffff', '#804000', '#ff0000', '#000000', '#0000ff']])
    for i, key in enumerate(COLORS):
        check('CollectionColors/'+key, [inspect(f'/Colors << /{key} [{v}] >>')['colors'][i]
              for v in ('0 1 0', '.5 0 1')], ['#00ff00', '#8000ff'])
    for key in ('CollectionSplit', 'CollectionColors'):
        check(key+'/Type', [inspect(LAYOUT.replace('/Type /'+key, t))['complete'] for t in
              ('', '/Type /'+key, '/Type /Page')], [1, 1, 0])
    check('Collection/Split', [(v['direction'], v['position']) for v in (blank, c)], [('', -1), ('H', 37.5)])
    check('CollectionSplit/Direction', [(v['direction'], v['position']) for v in
          (inspect(LAYOUT.replace('/H ', '/'+d+' ')) for d in ('H', 'V', 'N'))], [('H', 37.5), ('V', 37.5), ('N', -1)])
    check('CollectionSplit/Position', [(v['complete'], v['position']) for v in
          (inspect(LAYOUT.replace('37.5', n)) for n in ('0', '100', '101', '-1'))], [(1, 0), (1, 100), (0, -1), (0, -1)])
    for bad in ('[0]', '[1 0 0 1]', '[1 0 2]', '[0 /X 1]'):
        assert not inspect('/Colors << /CardBorder '+bad+' >>')['complete']
    for count, nested, limit in [(32, True, 32), (33, True, 32), (256, False, 256), (257, False, 256)]:
        nodes = []
        for n in range(count):
            parent = f'/Parent {13+n if nested else 14} 0 R' if n else ''
            edge = 'Child' if nested or n == 0 else 'Next'
            link = f'/{edge} {15+n} 0 R' if n+1 < count else ''
            nodes.append(f'<< /ID {n} /Name (n{n}) {parent} {link} >>'.encode())
        result = inspect('/Folders 14 0 R', nodes, '(<0>a) 8 0 R (<1>b) 10 0 R')
        assert result['complete'] == (count <= limit) and len(result['folders']) == limit
    # Exercise row indexing with missing values, escaped duplicate keys and a stale reference.
    schema = ' '.join(f'/k{i} << /Subtype /N /N (n) >>' for i in range(12))
    item = '/CI << /k1 4 /k#31 8 /k5 9 1 R /k11 42 >>'
    indexed = read(portfolio(document, schema=schema, sort='', item=item), files=True)[0]['collection']
    assert not indexed['complete'] and [x['value'] for x in indexed['rows'][0]] == [None, 4]+[None]*9+[42]


def reference_portfolio(document, probe):
    from io import BytesIO
    import json
    import pymupdf
    from pypdf import PdfReader

    data = portfolio(document, settings=LAYOUT+' /View /T', folders=FOLDERS, names=FOLDER_NAMES)
    _, note, pixels = subprocess.check_output([probe, '--files', '120'], input=data).split(b'\n', 2)
    actual = json.loads(note)
    c = actual['collection']
    root = PdfReader(BytesIO(data)).trailer['/Root']
    declaration = root['/Collection']
    names = root['/Names']['/EmbeddedFiles']['/Names']
    assert c['complete'] and c['view'] == declaration['/View'][1:]
    assert c['initialFile'] == names[::2].index(declaration['/D'])
    split = declaration['/Split']
    assert (c['direction'], c['position']) == (split['/Direction'][1:], split['/Position'])
    colors = declaration['/Colors']
    assert c['colors'] == ['#'+''.join(f'{int(float(x)*255+.5):02x}' for x in colors['/'+k]) for k in COLORS]
    folders = []

    def visit(node, parent):
        while node is not None:
            index = len(folders)
            folders.append((node['/ID'], node['/Name'], parent))
            if '/Child' in node:
                visit(node['/Child'], index)
            node = node['/Next'] if '/Next' in node else None

    visit(declaration['/Folders'], -1)
    assert [(f['id'], f['name'], f['parent']) for f in c['folders']] == folders
    ids = [f[0] for f in folders]
    assert c['rowFolders'] == [ids.index(int(name[1:name.index('>')])) for name in names[::2]]
    assert c['folders'][1]['cells'][1]['value'] == declaration['/Folders']['/Child']['/CI']['/Cost']
    schema = declaration['/Schema']
    keys = sorted((k for k in schema if k != '/Type'), key=lambda k: schema[k].get('/O', 999))
    assert [f['key'] for f in c['fields']] == [k[1:] for k in keys]
    assert [f['label'] for f in c['fields']] == [schema[k]['/N'] for k in keys]
    sort = declaration['/Sort']
    ordered = sorted((f for f in c['fields'] if f['sortRank'] >= 0), key=lambda f: f['sortRank'])
    assert [f['key'] for f in ordered] == [k[1:] for k in sort['/S']]
    assert [f['ascending'] for f in ordered] == [v.value for v in sort['/A']]
    assert len(c['rows']) == len(names)//2 == 2
    for i, row in enumerate(c['rows']):
        spec = names[2*i+1].get_object()
        item = spec['/CI']
        amount = item['/Cost']
        value = amount['/D'] if isinstance(amount, dict) else amount
        prefix = amount['/P'] if isinstance(amount, dict) else None
        assert row[1]['prefix'] == prefix
        assert [cell['value'] for cell in row] == [spec.get('/UF', spec['/F']), value, item['/Tag']]
    with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
        assert pdf.embfile_names() == names[::2]
        assert pixels == pdf[0].get_pixmap().samples
    print('pypdf matched folder links, colors, split, columns and typed rows. MuPDF matched files and raster.')
    data = dense_portfolio(document, 64)
    _, note, pixels = subprocess.check_output([probe, '--files', '120'], input=data).split(b'\n', 2)
    dense = json.loads(note)['collection']
    names = PdfReader(BytesIO(data)).trailer['/Root']['/Names']['/EmbeddedFiles']['/Names']
    assert dense['complete'] and len(dense['rows']) == 256 and len(dense['fields']) == 64
    for row, ref in zip(dense['rows'], names[1::2], strict=True):
        item = ref.get_object()['/CI']
        assert [v['value'] for v in row] == [item[f'/key{n}'] for n in range(64)]
    with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
        assert pixels == pdf[0].get_pixmap().samples
    print('pypdf matched all 16,384 indexed cells and MuPDF matched all 14,400 pixels.')


def compare_portfolio(document, read, check):
    def inspect(**options):
        result, pixel = read(portfolio(document, **options), files=True)
        assert result['complete'] and [f['objectNumber'] for f in result['files']] == [8, 10, 8]
        assert pixel(20, 20) == '000000' and pixel(45, 20) == 'ffffff'
        return result.get('collection')

    def valid(**options):
        c = inspect(**options)
        assert c['complete'] and len(c['rows']) == 2, options
        return c

    def fields(**options):
        return valid(**options)['fields']

    def values(**options):
        return [cell['value'] for cell in valid(**options)['rows'][0]]

    check('Catalog/Collection', [inspect(ref=''), valid()['view'], inspect(ref='12 1 R')['complete']], [None, 'T', 0])
    check('Collection/View', [valid(settings=s)['view'] for s in ('', '/View /T', '/View /H')], ['D', 'T', 'H'])
    check('Collection/D', [valid(settings=s)['initialFile'] for s in ('', '/D (A)', '/D (B)')], [-1, 0, 1])
    assert valid(names='<410042> 8 0 R <410043> 10 0 R', settings='/D <410043>')['initialFile'] == 1
    assert not inspect(settings='/D (missing)')['complete']
    assert not inspect(settings='/View /C')['complete']
    check('Collection/Schema', [values(schema='', sort=''), values()], [[], ['Notes.txt', 12.5, 'Proof']])
    for model, option, original in [('Collection', 'settings', '/Type /Collection'),
            ('CollectionSchema', 'schema', SCHEMA), ('CollectionField', 'schema', SCHEMA),
            ('CollectionItem', 'item', ITEM), ('CollectionSubitem', 'item', ITEM), ('CollectionSort', 'sort', SORT)]:
        token = '/Type /'+model
        check(model+'/Type', [inspect(**{option:original.replace(token, v)})['complete']
                              for v in (token, '', '/Type /Page')], [1, 1, 0])
    check('CollectionSchema/*', [[f['key'] for f in fields(schema=s, sort='')] for s in
          (SCHEMA, SCHEMA+' /When << /Subtype /D /N (Day) >>')], [['Name', 'Cost', 'Tag'], ['Name', 'Cost', 'Tag', 'When']])
    check('CollectionField/O', values(schema=SCHEMA.replace('/O 2', '/O 0')), [12.5, 'Notes.txt', 'Proof'])
    check('CollectionField/N', [fields(schema=SCHEMA.replace('(Price)', n))[1]['label']
          for n in ('(Price)', '<FEFF004100F1>')], ['Price', 'Añ'])
    check('CollectionField/V', [f['visible'] for f in fields()], [1, 1, 0])
    check('CollectionField/E', [f['editable'] for f in fields()], [0, 1, 0])
    types = ['F', 'Desc', 'Size', 'CompressedSize', 'CreationDate', 'ModDate']
    schema = ' '.join(f'/k{i} << /Subtype /{t} /N ({t}) /O {i} >>' for i, t in enumerate(types))
    check('CollectionField/Subtype', values(schema=schema, sort=''),
          ['Notes.txt', 'Review', 5, 5, '2020-03-01T00:00:00', '2021-03-01T00:00:00'])
    check('FileSpecification/CI', [values(item=v) for v in ('', ITEM)],
          [['Notes.txt', None, None], ['Notes.txt', 12.5, 'Proof']])
    check('CollectionItem/*', values(schema=SCHEMA+' /When << /Subtype /D /N (Date) >>'),
          ['Notes.txt', 12.5, 'Proof', '2024-02-29T00:00:00'])
    check('CollectionSubitem/D', [values(item=ITEM.replace('12.5', v))[1] for v in ('0', '-3.25')], [0, -3.25])
    check('CollectionSubitem/P', [valid(item=ITEM.replace('/P (USD)', v))['rows'][0][1]['prefix']
          for v in ('', '/P (EUR)')], [None, 'EUR'])
    check('Collection/Sort', [[f['sortRank'] for f in fields(sort=v)] for v in ('', SORT)], [[-1, -1, -1], [1, 0, -1]])
    check('CollectionSort/S', [[f['sortRank'] for f in fields(sort='/Sort << /S '+v+' >>')]
          for v in ('/Tag', '[/Name /Cost]')], [[-1, -1, 0], [0, 1, -1]])
    check('CollectionSort/A', [[f['ascending'] for f in fields(sort=v)] for v in
          (SORT, '/Sort << /S /Name /A false >>', '/Sort << /S /Name >>')], [[1, 0, 1], [0, 1, 1], [1, 1, 1]])
    for bad in ('/S /NoSuch', '/S [/Cost /Cost]', '/S [/Cost /Name] /A [true]', '/S /Name /A 1'):
        c = inspect(sort='/Sort << '+bad+' >>')
        assert not c['complete'] and all(f['sortRank'] == -1 for f in c['fields'])
    for bad in ('/Cost (bad)', '/Cost << /P (missing) >>', '/Tag 9 1 R', '/Cost << /D 2 /P 1 >>'):
        c = inspect(item='/CI << '+bad+' >>')
        assert not c['complete'] and c['rows'][1][1]['value'] == 2
    assert not inspect(schema=' '.join(f'/k{i} << /Subtype /S /N (x) >>' for i in range(65)), sort='')['complete']


def compare_files(document, read, check):
    compare_portfolio(document, read, check)
    compare_folders(document, read, check)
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
