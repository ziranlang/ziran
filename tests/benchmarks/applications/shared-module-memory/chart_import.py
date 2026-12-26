"""Locate chart loss before launching either editor, using the pilot inputs."""
import gzip
from pathlib import Path
import tempfile
from xml.etree import ElementTree as ET
from zipfile import ZipFile

from document_check import profile
from documents import fixture


def chart_count(path):
    if path.suffix == '.gnumeric':
        with gzip.open(path) as stream:
            objects = ET.parse(stream).findall('.//{*}Objects/*')
            return sum(obj.tag.split('}')[-1] in ('SheetObjectGraph', 'GnmGraph')
                       for obj in objects)
    with ZipFile(path) as archive:
        if path.suffix == '.xlsx':
            drawing = ET.fromstring(archive.read('xl/drawings/drawing1.xml'))
            chart = ET.fromstring(archive.read('xl/charts/chart1.xml'))
            if drawing.find('.//{*}chart') is None or chart.find('.//{*}barChart') is None:
                raise ValueError('expected an anchored bar chart in the source')
            return 1
        return sum(len(ET.fromstring(archive.read(name)).findall('.//{*}chart'))
                   for name in archive.namelist() if name.split('/')[-1] == 'content.xml')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        passed = True
        for kind in 'AB':
            home = Path(tmp) / kind
            output = fixture(profile(home), kind, 17)
            source = chart_count(home / 'generated.xlsx')
            saved = chart_count(output)
            print(f'XLSX charts {source}, {output.suffix} charts {saved}')
            passed &= saved == source
        if not passed:
            raise SystemExit('Chart lost during ssconvert conversion before editor launch')
