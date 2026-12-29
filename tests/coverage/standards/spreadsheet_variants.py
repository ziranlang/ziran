"""Additional chart and worksheet inputs for the portable workbook model tests."""
from pathlib import Path
import re
import zipfile
from lxml import etree as ET

DOCUMENTS = Path(__file__).resolve().parents[3] / 'modules/spreadsheet/tests/documents'
CHARTS = ('bar', 'bar3D', 'line', 'line3D', 'area', 'area3D', 'pie', 'pie3D', 'ofPie',
          'doughnut', 'scatter', 'bubble', 'radar', 'stock', 'surface', 'surface3D')
CHART = 'http://schemas.openxmlformats.org/drawingml/2006/chart'
DRAWING = 'http://schemas.openxmlformats.org/drawingml/2006/main'


def chart(kind, group_labels=False):
    family = kind.removesuffix('3D')
    pie = family in ('pie', 'ofPie', 'doughnut')
    xy = family in ('scatter', 'bubble')
    surface = family == 'surface'
    labels = '<dLbls><showVal val="1"/></dLbls>'
    prefix = {'bar': '<barDir val="bar"/>', 'radar': '<radarStyle val="filled"/>',
              'scatter': '<scatterStyle val="marker"/>', 'ofPie': '<ofPieType val="pie"/>'}.get(family, '')
    if family in ('bar', 'line', 'area'):
        prefix += '<grouping val="stacked"/>'
    if family != 'stock' and not surface:
        prefix += f'<varyColors val="{int(not pie)}"/>'

    def literal(tag, values, data='num'):
        points = ''.join(f'<pt idx="{i}"><v>{v}</v></pt>' for i, v in enumerate(values))
        return f'<{tag}><{data}Lit><ptCount val="{len(values)}"/>{points}</{data}Lit></{tag}>'

    def series(index):
        body = f'<idx val="{index}"/><order val="{index}"/><tx><v>Sales {index}</v></tx>'
        if family in ('line', 'scatter', 'radar', 'stock'):
            body += '<marker><symbol val="diamond"/></marker>'
        if not surface:
            ink = '<a:solidFill><a:srgbClr val="D32457"/></a:solidFill>'
            body += f'<dPt><idx val="1"/><spPr>{ink}<a:ln w="25400">{ink}</a:ln></spPr></dPt>'
            if not group_labels:
                body += labels
        if family in ('bar', 'area', 'bubble', 'scatter', 'line', 'stock'):
            body += '<trendline><trendlineType val="linear"/></trendline>'
        if xy:
            body += literal('xVal', [1, 2]) + literal('yVal', [21, 43])
            if family == 'bubble':
                body += literal('bubbleSize', [5, 9])
        else:
            body += literal('cat', ['Apr', 'May'], 'str') + literal('val', [17 + index, 23 + index])
        if family in ('line', 'stock', 'scatter'):
            body += '<smooth val="1"/>'
        return f'<ser>{body}</ser>'

    # Removing the first series must leave a usable plot. Stock needs three
    # remaining price series and a surface needs two rows of values.
    count = 4 if family == 'stock' else 3 if surface else 1
    body = prefix + ''.join(series(i) for i in range(count))
    if group_labels and not surface:
        body += labels
    if family in ('bar', 'ofPie'):
        body += '<gapWidth val="83%"/>'
    if kind == 'bar':
        body += '<overlap val="23%"/>'
    if kind in ('pie', 'doughnut'):
        body += '<firstSliceAng val="38"/>'
    if kind == 'doughnut':
        body += '<holeSize val="33%"/>'
    if not pie:
        body += '<axId val="13"/><axId val="14"/>'
        if kind in ('line3D', 'surface3D'):
            body += '<axId val="15"/>'
    plot = f'<{kind}Chart>{body}</{kind}Chart>'
    if not pie:
        axis = 'valAx' if xy else ('dateAx' if group_labels else 'catAx')
        for axis_type, number, side in [(axis, 13, 'b'), ('valAx', 14, 'l')]:
            step = '<majorUnit val="3"/>' if axis_type != 'catAx' else ''
            plot += (f'<{axis_type}><axId val="{number}"/><scaling><orientation val="maxMin"/>'
                     f'<max val="76"/><min val="2"/></scaling><delete val="1"/><axPos val="{side}"/>'
                     f'<majorGridlines/><numFmt formatCode="0.000" sourceLinked="0"/>'
                     f'<crossAx val="{27-number}"/>{step}</{axis_type}>')
    return (f'<chartSpace xmlns="{CHART}" xmlns:a="{DRAWING}"><chart><plotArea>{plot}</plotArea>'
            '<legend><legendPos val="b"/></legend></chart></chartSpace>').encode()


def worksheet(data):
    root = ET.fromstring(data)
    fields = {
        'sheetView': dict(showFormulas='1', showRowColHeaders='0', rightToLeft='1',
                          showOutlineSymbols='0', topLeftCell='D7'),
        'outlinePr': dict(summaryBelow='0', summaryRight='0'),
        'selection': dict(activeCell='B3', sqref='B3:D7'),
        'pane': dict(topLeftCell='F9'), 'row': dict(collapsed='1'), 'col': dict(collapsed='1'),
        'pageMargins': dict(top='1.4', bottom='1.2', left='0.6', right='0.4', header='0.2', footer='0.3'),
        'printOptions': dict(verticalCentered='1', headings='1'),
        'pageSetup': dict(pageOrder='overThenDown', draft='1', blackAndWhite='1', scale='63',
                          fitToWidth='4', fitToHeight='2', cellComments='atEnd'),
    }
    for key, attrs in fields.items():
        node = root.find('.//{*}' + key)
        if node is not None:
            node.attrib.update(attrs)
    return ET.tostring(root)


def parts_for(document, strict=False):
    variant, _, filename = document.rpartition(':')
    with zipfile.ZipFile(DOCUMENTS / filename) as package:
        parts = {n: package.read(n) for n in package.namelist()}
    if variant == 'layout':
        key = 'xl/worksheets/sheet1.xml'
        parts[key] = worksheet(parts[key])
    elif variant:
        parts['xl/charts/chart1.xml'] = chart(variant.rstrip('+'), variant.endswith('+'))
    if strict:
        for name, data in parts.items():
            if name.endswith(('.xml', '.rels')):
                for family in (b'spreadsheetml', b'drawingml', b'officeDocument'):
                    data = data.replace(b'http://schemas.openxmlformats.org/' + family + b'/2006/',
                                        b'http://purl.oclc.org/ooxml/' + family + b'/')
                if name.startswith('xl/charts/'):
                    data = re.sub(rb'(<(?:\w+:)?(?:gapWidth|overlap|holeSize) val="-?\d+)"',
                                  rb'\1%"', data)
                parts[name] = data
    return parts
