"""Exercise the on-disk isolation oracle, including CSV-invisible changes."""
from pathlib import Path
import subprocess
import tempfile
import unittest

from openpyxl import load_workbook

from document_check import check, check_cells, check_pair, profile
from documents import fixture


class DocumentCheckTest(unittest.TestCase):
    def test_pair(self):
        with tempfile.TemporaryDirectory() as tmp:
            check_pair(Path(tmp))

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
