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
    first, second = book.worksheets
    for sheet in book:
        for row in sheet.values:
            for cell in row:
                if isinstance(cell, str) and peer in cell:
                    raise ValueError(f'peer marker in {sheet.title}')

    def expect(sheet, row, expected):
        actual = tuple(sheet.cell(row, col).value for col in range(1, len(expected) + 1))
        if actual != expected:
            mode = 'values' if values else 'formulas'
            raise ValueError(f'{sheet.title} row {row} {mode}: {actual!r} != {expected!r}')

    if first.dimensions != 'A1:E4097' or second.dimensions != 'A1:A1':
        raise ValueError('unexpected sheet dimensions')
    if first['D1'].number_format != '0.00000000':
        raise ValueError('First!D1 lost precision format')
    expect(first, 1, (seed, seed * 2 if values else '=A1*2', 'π-' + marker,
                      1.23456789, '#DIV/0!' if values else '=1/0'))
    expect(second, 1, ('isolated-' + marker,))
    for row in range(2, 4098):
        result = (row - 1) * 3 if values else f'=A{row}*3'
        expect(first, row, (row - 1, result, None, None, None))


def check(env, path, seed, peer):
    home = Path(env['HOME'])
    if home.name == peer:
        raise ValueError('identical profile markers')
    # Read back the persisted format, never the generator's source XLSX.
    with tempfile.TemporaryDirectory(dir=home) as tmp:
        output = Path(tmp) / 'reopened.xlsx'
        subprocess.run(['ssconvert', path, output], env=env, check=True, timeout=20)
        for values in (False, True):
            book = load_workbook(output, data_only=values)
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
