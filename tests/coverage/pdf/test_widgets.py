"""Read-only form values, inheritance and page widget appearances."""
from operators import stream


TYPES = {'FieldTx': ('Tx', 0, 'text'), 'FieldChoice': ('Ch', 0, 'listBox'),
         'FieldBtnCheckbox': ('Btn', 0, 'checkbox'), 'FieldBtnRadio': ('Btn', 32768, 'radio'),
         'FieldBtnPush': ('Btn', 65536, 'pushButton'), 'FieldSig': ('Sig', 0, 'signature')}
DA = '/DA (/F1 10 Tf 0 g) /DR << /Font << /F1 7 0 R >> >>'
FORM = '/Type /XObject /Subtype /Form /BBox [0 0 20 20] /Resources << >>'
ON = stream(FORM, '1 0 0 rg 0 0 20 20 re f')
OFF = stream(FORM, '0 0 1 rg 0 0 20 20 re f')
OPTIONS = '[[(a) (Alpha)] (Beta) [(c) (Gamma)]]'


def fixture(document, model='FieldTx', *, merged=False, parent='10 0 R', kids='8 0 R',
            root='10 0 R', form=DA, ancestor='', widget='', catalog=None, extra=(), **entries):
    ft, flags, _ = TYPES[model]
    fields = dict(FT='/'+ft, Ff=str(flags), T='(item)', TU='(Hint)', TM='(export)')
    fields.update(entries)
    terminal = ' '.join(f'/{key} {v}' for key, v in fields.items() if v is not None)
    button = model in ('FieldBtnCheckbox', 'FieldBtnRadio')
    ap = '/AP << /N << /Yes 11 0 R /Off 12 0 R >> >>' if button else '/AP << /N 11 0 R >>'
    if button and '/AS ' not in widget:
        widget += ' /AS /Yes'
    body = f'/Type /Annot /Subtype /Widget /Rect [10 10 30 30] /P 4 0 R {ap} {widget}'
    leaf = f'{terminal} /Parent {parent}' if merged else '/Parent 9 0 R'
    branch = '8 0 R' if merged else '9 0 R'
    objects = [f'<< {body} {leaf} >>'.encode(), f'<< {terminal} /Kids [{kids}] /Parent {parent} >>'.encode(),
             f'<< /T (order) /Kids [{branch}] {ancestor} >>'.encode(), ON, OFF,
             f'<< /Fields [{root}] {form} >>'.encode()]
    return document('', attributes='/Annots [8 0 R]', extra=[*objects, *extra],
                    catalog='/AcroForm 13 0 R' if catalog is None else catalog)


def dense(document, count):
    refs = ' '.join(f'{i+9} 0 R' for i in range(count))
    fields = [f'<< /T (rows) /FT /Tx /Ff 1 /Kids [{refs}] >>'.encode()]
    fields += [(f'<< /Type /Annot /Subtype /Widget /Parent 8 0 R /Rect [{i%32*3} {i//32*2} '
                f'{i%32*3+3} {i//32*2+2}] /T (row{i}) /V ({i}) >>').encode() for i in range(count)]
    return document('0 0 60 80 re f', attributes=f'/Annots [{refs}]', extra=fields,
                    catalog=f'/AcroForm << /Fields [8 0 R] {DA} >>')


def compare_widgets(document, read, check):
    def inspect(model='FieldTx', **fields):
        data, pixel = read(fixture(document, model, **fields), widgets=True)
        assert pixel(50, 50) == 'ffffff'
        return data, pixel(20, 20)

    def field(model='FieldTx', **fields):
        data, _ = inspect(model, **fields)
        assert data['complete'] and len(data['widgets']) == 1, (model, fields, data)
        return data['widgets'][0]

    def valid(model='FieldTx', **fields):
        data, _ = inspect(model, **fields)
        assert bool(data['widgets']) == bool(data['complete'])
        return bool(data['complete'])

    check('AnnotWidget/H', [field(widget=h)['H'] for h in ('', '/H /N', '/H /O', '/H /P', '/H /T')], list('INOPT'))
    check('AnnotWidget/MK', [field(widget=mk)['MK'] is not None for mk in ('', '/MK << >>')], [False, True])
    for key, value, default, expected in [('R', '-90', 0, 270), ('BC', '[0.5]', '', '#808080'),
                                           ('BG', '[1 0 0 0]', '', '#00ffff'), ('TP', '6', 0, 6),
                                           ('CA', '<FEFF00430061006600E9>', '', 'Café'),
                                           ('RC', '(Hover)', '', 'Hover'), ('AC', '(Press)', '', 'Press')]:
        def appearance(widget, extra=()):
            return field('FieldBtnPush', widget=widget, extra=extra)['MK'][key]
        check('AppearanceCharacteristics/'+key,
              [appearance('/MK << >>'), appearance(f'/MK << /{key} {value} >>'),
               appearance('/MK 14 0 R', [f'<< /{key} 15 0 R >>'.encode(), value.encode()])],
              [default, expected, expected])
    for bad in ('/H /X', '/MK 14 1 R', '/MK []', '/MK << /R 45 >>', '/MK << /TP 7 >>',
                '/MK << /BC [1 2] >>', '/MK << /BG /Red >>', '/MK << /CA /Name >>'):
        assert not valid('FieldBtnPush', widget=bad)
    assert field(ancestor='/MK << /R 180 >> /H /P')['MK'] is None
    assert field(widget='/MK << /BC [] /BG [] >>')['MK']['BC'] == ''
    for mode in ('N', 'P'):
        _, pixel = inspect('FieldBtnPush', widget=f'/H /{mode} /MK << /BG [0 1 0] /CA (Press) >>')
        assert pixel == 'ff0000'
    check('Catalog/AcroForm', [valid(catalog=c) for c in (None, '', '/AcroForm 13 1 R')], [True, False, False])
    check('InteractiveForm/Fields', [valid(root=v) for v in ('', '10 0 R')], [False, True])
    check('ArrayOfFields/*', [valid(root=v) for v in ('10 0 R', '10 1 R')], [True, False])
    check('InteractiveForm/DA', [field(form=v)['DA'] for v in (DA, DA.replace('10', '14'))],
          ['/F1 10 Tf 0 g', '/F1 14 Tf 0 g'])
    check('InteractiveForm/Q', [field(form=DA+v)['Q'] for v in ('', ' /Q 2')], [0, 2])
    for model, (_, flags, kind) in TYPES.items():
        original = field(model)
        check(model+'/FT', [original['kind'], valid(model, FT='/Invalid')], [kind, False])
        check(model+'/Parent', [valid(model, parent=p) for p in ('10 0 R', '10 1 R')], [True, False])
        check(model+'/Kids', [valid(model, kids=k) for k in ('8 0 R', '8 1 R')], [True, False])
        for key, override, first, second in [('T', '<FEFF00430061006600E9>', 'order.item', 'order.Café'),
                                              ('TU', '(New hint)', 'Hint', 'New hint'),
                                              ('TM', '(key2)', 'export', 'key2'), ('Ff', str(flags+1), flags, flags+1)]:
            check(model+'/'+key, [original[key], field(model, **{key: override})[key]], [first, second])
    merged_note, _ = read(fixture(document, merged=True), annotations=True)
    assert merged_note['T'] == ''  # The partial name belongs only to the widget.
    for key, replacement, expected in [('T', '(amount)', 'order.amount'), ('TU', '(Total)', 'Total'),
                                       ('TM', '(sum)', 'sum'), ('Ff', '2', 2)]:
        check('AnnotWidget/'+key, [field(merged=True, **{key: replacement})[key], field(merged=True)[key]],
              [expected, {'T': 'order.item', 'TU': 'Hint', 'TM': 'export', 'Ff': 0}[key]])
    check('AnnotWidget/Parent', [valid(merged=True, parent=p) for p in ('10 0 R', '9 1 R')], [True, False])
    for key in ('V', 'DV'):
        check('FieldTx/'+key, [field(**{key: v})[key] for v in (None, '()', '<FEFF00430061006600E9>')],
              [[], [''], ['Café']])
        for model in ('FieldBtnCheckbox', 'FieldBtnRadio'):
            check(model+'/'+key, [field(model, **{key: v})[key] for v in ('/Off', '/Yes')], [['Off'], ['Yes']])
        check('FieldChoice/'+key, [field('FieldChoice', Opt=OPTIONS, **{key:v})[key] for v in ('(a)', '(Beta)')],
              [['a'], ['Beta']])
    for key, value, expected in [('DA', '(/F1 9 Tf 1 g)', ['/F1 10 Tf 0 g', '/F1 9 Tf 1 g']),
                                 ('MaxLen', '48', [-1, 48]), ('Q', '1', [0, 1])]:
        check('FieldTx/'+key, [field()[key], field(**{key:value})[key]], expected)
    def choice(**entries):
        return field('FieldChoice', Opt=OPTIONS, **entries)
    check('FieldChoice/Opt', [field('FieldChoice')['exports'], choice()['exports']], [[], ['a', 'Beta', 'c']])
    check('ArrayOfFieldChoiceOpt/*', [field('FieldChoice', Opt=opt)['labels'] for opt in
                                     (OPTIONS, OPTIONS.replace('Gamma', 'Other'))],
          [['Alpha', 'Beta', 'Gamma'], ['Alpha', 'Beta', 'Other']])
    check('FieldChoice/TI', [choice(TI=v)['TI'] for v in ('0', '2')], [0, 2])
    check('FieldChoice/I', [field('FieldChoice', Opt='[[(a) (First)] [(a) (Last)]]', V='(a)', I=v)['I']
                            for v in ('[0]', '[1]')], [[0], [1]])
    multi = choice(Ff='2097152', I='[0 2]', V='[(a) (c)]')
    assert multi['V'] == ['a', 'c'] and multi['I'] == [0, 2]
    assert choice(Ff='131072')['kind'] == 'comboBox'
    inherited = field(FT=None, Ff=None, ancestor='/FT /Tx /Ff 3 /MaxLen 21 /V (family) /Q 1')
    assert [inherited[k] for k in ('Ff', 'MaxLen', 'V', 'Q')] == [3, 21, ['family'], 1]
    # Decode keys before indexing them. A collision must still require the
    # exact key, and duplicate keys keep their original first-match order.
    escaped = field(FT=None, Ff=None, V=None,
                    ancestor='/F#54 /Tx /F#66 7 /Ff 3 /#56 (first) /V (second) /#51 2')
    assert (escaped['Ff'], escaped['V'], escaped['Q']) == (7, ['first'], 2)
    assert field(ancestor='/fT /Ch /ff 7 /v (decoy) /q 2', Ff=None)['Ff'] == 0
    assert field(ancestor='/fT /Ch /ff 7 /v (decoy) /q 2')['V'] == []
    for state, color in [('Yes', 'ff0000'), ('Off', '0000ff')]:
        data, painted = inspect('FieldBtnCheckbox', V='/Yes', widget='/AS /'+state)
        w = data['widgets'][0]
        assert (w['V'], w['AS'], painted) == (['Yes'], state, color)
    assert not valid(parent='9 0 R', kids='8 0 R 9 0 R')
    assert not valid(V='9 1 R', ancestor='/V (stale)') and not valid(MaxLen='-1')
    for bad in ('[2 1]', '[0 0]', '[-1]', '[3]'):
        assert not valid('FieldChoice', Opt=OPTIONS, I=bad)
    assert not valid('FieldChoice', Opt='[[(short)]]')
    assert not valid('FieldChoice', Opt='['+'(x) '*8193+']')
    # Two widgets share a field value but have distinct on states and page order.
    radio = [b'<< /FT /Btn /Ff 32768 /T (group) /V /Blue /Kids [9 0 R 10 0 R] >>',
             b'<< /Subtype /Widget /Parent 8 0 R /Rect [10 10 30 30] /AS /Off /AP << /N << /Red 11 0 R /Off 12 0 R >> >> >>',
             b'<< /Subtype /Widget /Parent 8 0 R /Rect [40 10 60 30] /AS /Blue /AP << /N << /Blue 12 0 R /Off 11 0 R >> >> >>',
             ON, OFF, b'<< /Subtype /Widget /Parent 8 1 R /Rect [70 10 90 30] >>']
    for extra in ('', '13 0 R '):
        data = document('', attributes=f'/Annots [10 0 R {extra}9 0 R]', extra=radio,
                        catalog='/AcroForm << /Fields [8 0 R] >>')
        result, _ = read(data, widgets=True)
        assert result['complete'] == (not extra)
        assert [(w['annotation'], w['T'], w['V'], w['AS']) for w in result['widgets']] == [
            (0, 'group', ['Blue'], 'Blue'), (2 if extra else 1, 'group', ['Blue'], 'Off')]
    result, _ = read(dense(document, 512), widgets=True)
    assert result['complete'] and [(w['annotation'], w['T'], w['V'], w['Ff']) for w in result['widgets']] == [
        (i, f'rows.row{i}', [str(i)], 1) for i in range(512)]


def independent_widgets():
    from io import BytesIO
    import json
    from pathlib import Path
    import subprocess
    import tempfile
    import pymupdf
    from pypdf import PdfReader
    from run import document, HERE, MODULE

    kinds = {'Text': 'text', 'CheckBox': 'checkbox', 'RadioButton': 'radio', 'Button': 'pushButton',
             'ListBox': 'listBox', 'ComboBox': 'comboBox', 'Signature': 'signature'}
    fields = [('FieldTx', dict(V='<FEFF00430061006600E9>', DV='(Tea)', MaxLen='48')),
              ('FieldChoice', dict(Opt=OPTIONS, V='(Beta)', DV='(a)')),
              ('FieldChoice', dict(Opt=OPTIONS, V='(Beta)', Ff='131072')),
              ('FieldBtnCheckbox', dict(V='/Yes', DV='/Off')),
              ('FieldBtnRadio', dict(V='/Yes', DV='/Off')),
              ('FieldBtnPush', {}), ('FieldSig', {})]
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp)/'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-Wall', '-Wextra', '-Werror', '-I', MODULE,
                        HERE/'probe.c', MODULE/'reader.c', '-o', probe, *flags.split(), '-lm'], check=True)
        for merged in (False, True):
            for position in range(7):
                mk = (f'<< /R 90 /TP {position} /BC [1 0 0] /BG [0 1 0] /CA (Press) '
                      '/RC (Hover) /AC <FEFF00430061006600E9> >>')
                data = fixture(document, 'FieldBtnPush', merged=merged, widget='/H /P /MK 14 0 R', extra=[mk.encode()])
                _, note, pixels = subprocess.check_output([probe, '--widgets', '120'], input=data).split(b'\n', 2)
                w, = json.loads(note)['widgets']
                obj = PdfReader(BytesIO(data)).pages[0]['/Annots'][0].get_object()
                assert w['H'] == obj['/H'][1:]
                for key in ('R', 'CA', 'RC', 'AC', 'TP'):
                    assert w['MK'][key] == obj['/MK']['/'+key]
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    page = pdf[0]
                    ref, = page.widgets()
                    assert ref.button_caption == w['MK']['CA']
                    for key, rgb in [('BC', ref.border_color), ('BG', ref.fill_color)]:
                        assert w['MK'][key] == '#' + bytes(round(c*255) for c in rgb).hex()
                ppm = subprocess.check_output(['pdftoppm', '-f', '1', '-l', '1', '-r', '72', '-singlefile', '-'],
                                              input=data, timeout=10)
                assert ppm == b'P6\n120 80\n255\n' + pixels
        print('14 widget appearance fixtures matched pypdf, MuPDF metadata and Poppler pixels.')
        total = 0
        for model, entries in fields:
            for merged in (False, True):
                data = fixture(document, model, merged=merged, **entries)
                _, note, pixels = subprocess.check_output([probe, '--widgets', '120'], input=data).split(b'\n', 2)
                result = json.loads(note)
                assert result['complete'] and len(result['widgets']) == 1
                actual = result['widgets'][0]
                ref = PdfReader(BytesIO(data)).get_fields()[actual['TM']]
                for key in ('V', 'DV'):
                    expected = [str(ref['/'+key]).removeprefix('/')] if '/'+key in ref else []
                    assert actual[key] == expected, (model, key, actual, ref)
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    page = pdf[0]
                    widget, = page.widgets()
                    assert widget.field_name == actual['T'] and widget.field_label == actual['TU']
                    assert widget.field_flags == actual['Ff'] and kinds[widget.field_type_string] == actual['kind']
                    assert widget.field_value == ''.join(actual['V']), (model, widget.field_value, actual)
                    if model == 'FieldChoice':
                        pairs = [(v, v) if isinstance(v, str) else v for v in widget.choice_values]
                        assert pairs == list(zip(actual['exports'], actual['labels']))
                    if model == 'FieldTx':
                        assert widget.text_maxlen == actual['MaxLen']
                    # MuPDF substitutes a graphic for unsigned signature fields.
                    # The reader paints the authored normal appearance, as Poppler does.
                    if model != 'FieldSig':
                        assert pixels == page.get_pixmap(annots=True).samples, (model, merged)
                ppm = subprocess.check_output(['pdftoppm', '-f', '1', '-l', '1', '-r', '72', '-singlefile', '-'],
                                              input=data, timeout=10)
                assert ppm == b'P6\n120 80\n255\n' + pixels, (model, merged)
                total += len(pixels)//3
        print(f'14 merged and separate widgets matched MuPDF and pypdf. {total} pixels matched Poppler. MuPDF matched the 12 non-signature rasters.')


if __name__ == '__main__':
    independent_widgets()
