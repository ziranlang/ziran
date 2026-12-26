"""Check both persisted pilot documents without opening either editor.

Coverage is limited to cells and sheets. ssconvert drops the generated XLSX
chart on import for both formats, so these checks cannot prove chart retention.
"""
import os
from pathlib import Path
import subprocess
import tempfile

from openpyxl import load_workbook


def profile(home):
    home.mkdir(mode=0o700)
    return dict(HOME=str(home), PATH=os.environ['PATH'], LC_ALL='C.UTF-8',
                TMPDIR=str(home), WERK_DATA=str(home / 'werk'),
                **{f'XDG_{key}_HOME': str(home / key)
                   for key in ('CACHE', 'CONFIG', 'STATE', 'DATA')})


def check_cells(book, seed, marker, peer, values):
    if book.sheetnames != ['First', 'Second']:
        raise ValueError(f'unexpected sheets {book.sheetnames}')
    mode = 'values' if values else 'formulas'
    # Saved ODS may extend formatting to column IV. Ignore only blank cells,
    # checking every stored value and streaming wide rows without retaining them.
    for sheet in book:
        count = 0
        for row, cells in enumerate(sheet.iter_rows(), 1):
            actual = tuple(cell.value for cell in cells)
            if any(isinstance(value, str) and peer in value for value in actual):
                raise ValueError(f'peer marker in {sheet.title}')
            if sheet.title == 'Second':
                expected = ('isolated-' + marker,) if row == 1 else ()
            elif row == 1:
                expected = (seed, seed * 2 if values else '=A1*2', 'π-' + marker,
                            1.23456789, '#DIV/0!' if values else '=1/0')
                if len(cells) < 4 or cells[3].number_format != '0.00000000':
                    raise ValueError('First!D1 lost precision format')
            elif row <= 4097:
                expected = (row - 1, (row - 1) * 3 if values else f'=A{row}*3')
            else:
                expected = ()
            if actual[:len(expected)] != expected or any(v is not None for v in actual[len(expected):]):
                raise ValueError(f'{sheet.title} row {row} {mode} mismatch')
            count += bool(expected)
        if count != (4097 if sheet.title == 'First' else 1):
            raise ValueError(f'missing rows in {sheet.title}')


def check(env, path, seed, peer):
    home = Path(env['HOME'])
    if home.name == peer:
        raise ValueError('identical profile markers')
    # Read back the persisted format, never the generator's source XLSX.
    with tempfile.TemporaryDirectory(dir=home) as tmp:
        output = Path(tmp) / 'reopened.xlsx'
        subprocess.run(['ssconvert', path, output], env=env, check=True, timeout=20)
        for values in (False, True):
            book = load_workbook(output, data_only=values, read_only=True)
            try:
                check_cells(book, seed, home.name, peer, values)
            finally:
                book.close()


def check_pair(root):
    from documents import fixture

    a = profile(root / 'standalone-alpha')
    b = profile(root / 'embedded-beta')
    ods = fixture(a, 'A', 17)
    gnumeric = fixture(b, 'B', 29)
    if ods.samefile(gnumeric) or (ods.suffix, gnumeric.suffix) != ('.ods', '.gnumeric'):
        raise ValueError('expected separate ODS and Gnumeric documents')
    check(a, ods, 17, Path(b['HOME']).name)
    check(b, gnumeric, 29, Path(a['HOME']).name)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        check_pair(Path(directory))
    print('ODS and Gnumeric fixture isolation passed')
