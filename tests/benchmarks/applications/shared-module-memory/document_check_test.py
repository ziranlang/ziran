"""Exercise the on-disk isolation oracle, including CSV-invisible changes."""
from pathlib import Path
import subprocess
import tempfile
import unittest

from openpyxl import load_workbook

from chart_import import chart_fixture, check_chart
from document_check import check, check_cells, check_pair, profile
from documents import fixture


class DocumentCheckTest(unittest.TestCase):
    def test_pair(self):
        with tempfile.TemporaryDirectory() as tmp:
            check_pair(Path(tmp))

    def test_chart_roundtrip(self):
        with tempfile.TemporaryDirectory() as tmp:
            for kind in 'AB':
                home = Path(tmp) / kind
                env = profile(home)
                path = chart_fixture(env, kind, 17)
                saved = home / ('saved' + path.suffix)
                subprocess.run(['ssconvert', path, saved], env=env, check=True, timeout=20)
                check_chart(saved)
                check(env, saved, 17, 'peer-beta')
                # A graph alone is insufficient. Reject a changed series even
                # when every sheet value and formula remains correct.
                from zipfile import ZipFile
                with ZipFile(home / 'generated.xlsx') as source, ZipFile(home / 'wrong.xlsx', 'w') as wrong:
                    for part in source.infolist():
                        data = source.read(part)
                        if part.filename == 'xl/charts/chart1.xml':
                            data = data.replace(b'$A$2:$A$5', b'$A$2:$A$6')
                        wrong.writestr(part, data)
                changed = home / ('wrong' + path.suffix)
                subprocess.run(['ssconvert', home / 'wrong.xlsx', changed], env=env, check=True, timeout=20)
                with self.assertRaisesRegex(ValueError, 'chart type or data'):
                    check_chart(changed)

    def test_style_only_extent(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp) / 'owner-alpha'
            fixture(profile(home), 'A', 17)
            book = load_workbook(home / 'generated.xlsx')
            self.addCleanup(book.close)
            sheet = book['Second']
            sheet['IV1'].number_format = '0.00'
            check_cells(book, 17, home.name, 'peer-beta', False)
            sheet['IV1'] = 0
            with self.assertRaisesRegex(ValueError, 'Second row 1 formulas'):
                check_cells(book, 17, home.name, 'peer-beta', False)

    def test_reject_corruption(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp) / 'owner-alpha'
            env = profile(home)
            fixture(env, 'A', 17)
            for suffix in ('ods', 'gnumeric'):
                for address, replacement, reason in (
                    ('B2049', 6144, 'row 2049 formulas'),
                    ('C2049', 'prefix isolated-peer-beta suffix', 'peer marker'),
                ):
                    with self.subTest(suffix=suffix, cell=address):
                        book = load_workbook(home / 'generated.xlsx')
                        book['First'][address] = replacement
                        source = home / 'changed.xlsx'
                        book.save(source)
                        book.close()
                        path = home / f'{address}.{suffix}'
                        subprocess.run(['ssconvert', source, path], env=env, check=True, timeout=20)
                        with self.assertRaisesRegex(ValueError, reason):
                            check(env, path, 17, 'peer-beta')


if __name__ == '__main__':
    unittest.main()
