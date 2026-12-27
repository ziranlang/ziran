"""Check the anchored chart and its source range before and after editor saves."""
import gzip
from pathlib import Path
import tempfile
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from document_check import profile
from documents import fixture


def check_chart(path):
    if path.suffix == '.gnumeric':
        with gzip.open(path) as stream:
            document = ET.parse(stream)
        graph, = document.findall('.//{*}Sheet/{*}Objects/{*}SheetObjectGraph')
        first = document.find('.//{*}Sheet')
        if first.findtext('{*}Name') != 'First' or graph not in first.find('{*}Objects'):
            raise ValueError('wrong Gnumeric chart sheet')
        plot, = graph.findall('.//{*}GogObject[@role="Plot"]')
        series, = plot.findall('.//{*}dimension[@id="1"]')
        if plot.get('type') != 'GogBarColPlot' or series.text != 'First!$A$2:$A$5':
            raise ValueError('wrong Gnumeric chart type or data')
        return

    with ZipFile(path) as archive:
        if path.suffix == '.xlsx':
            drawing = ET.fromstring(archive.read('xl/drawings/drawing1.xml'))
            chart = ET.fromstring(archive.read('xl/charts/chart1.xml'))
            anchor, = drawing.findall('.//{*}twoCellAnchor//{*}chart')
            ref, = chart.findall('.//{*}barChart/{*}ser/{*}val/{*}numRef/{*}f')
            if not anchor.attrib or ref.text != "'First'!$A$2:$A$5":
                raise ValueError('wrong source chart')
            return
        # Follow the object on the sheet. An orphaned chart part or the
        # enclosing office:chart element does not count as another plot.
        table = '{urn:oasis:names:tc:opendocument:xmlns:table:1.0}'
        chart = '{urn:oasis:names:tc:opendocument:xmlns:chart:1.0}'
        document = ET.fromstring(archive.read('content.xml'))
        sheet = document.find(f'.//{table}table[@{table}name="First"]')
        obj, = sheet.findall('.//{*}object')
        target = obj.attrib['{http://www.w3.org/1999/xlink}href'].removeprefix('./').rstrip('/')
        graph = ET.fromstring(archive.read(target + '/content.xml'))
        plot, = graph.findall(f'.//{chart}chart')
        series, = plot.findall(f'.//{chart}series')
        # ODF permits either spelling for a simple sheet identifier.
        addresses = ("$'First'.$A$2:.$A$5", "$First.$A$2:.$A$5")
        if (plot.get(chart+'class') != 'chart:bar' or
                series.get(chart+'values-cell-range-address') not in addresses):
            raise ValueError('wrong ODS chart type or data')


def chart_fixture(env, kind, seed):
    path = fixture(env, kind, seed, chart_namespaces=True)
    check_chart(Path(env['HOME']) / 'generated.xlsx')
    check_chart(path)
    return path


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        for kind in 'AB':
            output = chart_fixture(profile(Path(tmp) / kind), kind, 17)
            print(f'Anchored bar chart from First!A2:A5 survived XLSX to {output.suffix}')
