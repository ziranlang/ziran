"""Generate independent editor documents in the private pilot profiles."""
import csv
import os
from pathlib import Path
import subprocess
import tempfile
from openpyxl import Workbook
from openpyxl.chart import BarChart, Reference
from openpyxl.drawing.spreadsheet_drawing import TwoCellAnchor, AnchorMarker


def fixture(env, kind, seed, *, chart_namespaces=False):
    home = Path(env['HOME'])
    path = home/('werk/apps/workbook/documents/workbook.gnumeric' if kind == 'B' else 'a.ods')
    path.parent.mkdir(parents=True, exist_ok=True)
    source = home/'generated.xlsx'
    book = Workbook()
    sheet = book.active
    sheet.title = 'First'
    sheet.append([seed, '=A1*2', 'π-'+home.name, 1.23456789, '=1/0'])
    sheet['D1'].number_format = '0.00000000'
    for i in range(1, 4097):
        sheet.append([i, f'=A{i+1}*3'])
    chart = BarChart()
    chart.add_data(Reference(sheet, min_col=1, min_row=2, max_row=5))
    chart.anchor = TwoCellAnchor(_from=AnchorMarker(col=6, row=2), to=AnchorMarker(col=12, row=12))
    sheet.add_chart(chart)
    book.create_sheet('Second')['A1'] = 'isolated-'+home.name
    if chart_namespaces:
        # ssconvert 1.12.57 misses drawing namespaces first declared on a
        # child. Declare them at the part root. Preserve the historical
        # workbook generator unchanged for replay of the timed experiments.
        from io import BytesIO
        from xml.etree import ElementTree as ET
        from zipfile import ZipFile

        raw = BytesIO()
        book.save(raw)
        with ZipFile(raw) as src, ZipFile(source, 'w') as dest:
            for part in src.infolist():
                data = src.read(part)
                if part.filename in ('xl/drawings/drawing1.xml', 'xl/charts/chart1.xml'):
                    data = ET.tostring(ET.fromstring(data))
                dest.writestr(part, data)
    else:
        book.save(source)
    subprocess.run(['ssconvert', source, path], env=env, check=True, timeout=20)
    check(env, path, seed)
    return path


def check(env, path, seed):
    # Export both sheets from the persisted document, independently of ZX.
    with tempfile.TemporaryDirectory(dir=env['HOME']) as tmp:
        pattern = str(Path(tmp)/'%s.csv')
        subprocess.run(['ssconvert', '-S', '-T', 'Gnumeric_stf:stf_csv', path, pattern],
                       env=env, check=True, timeout=20)
        def read(name):
            with open(pattern % name, newline='') as stream:
                return list(csv.reader(stream))
        first = read('First')
        marker = Path(env['HOME']).name
        assert first[0][:5] == [str(seed), str(seed*2), 'π-'+marker, '1.23456789', '#DIV/0!'], first[0][:5]
        assert len(first) == 4097 and first[-1][:2] == ['4096', '12288']
        assert read('Second') == [['isolated-'+marker]]


if __name__ == '__main__':
    import sys
    if sys.argv[1:] == ['fixtures']:
        for kind in 'AB':
            with tempfile.TemporaryDirectory() as tmp:
                fixture(dict(os.environ, HOME=tmp, LC_ALL='C.UTF-8'), kind, 17)
    else:
        raise SystemExit('use documents.py fixtures or paired.py for editor trials')
