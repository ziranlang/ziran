"""An actual Gnumeric workbook, cells, formulas and independent sheet copies."""

CASES = {
    'gnumeric/workbook': [
        ('book = m.createWorkbook()', None),
        ('equal(book, None)', False),
        ('book.sheetCount()', 1),
        ('book.setCell(0, 0, 0, "6")', True),
        ('book.setCell(0, 0, 1, "7")', True),
        ('book.setCell(0, 0, 2, "=A1*B1")', True),
        ('book.evaluate()', None),
        ('book.cellDisplay(0, 0, 2)', '42'),
        ('book.duplicateSheet(0, "Copy")', True),
        ('book.sheetCount()', 2),
        ('book.sheetName(1)', 'Copy'),
        ('book.setCell(1, 0, 0, "3")', True),
        ('book.evaluate()', None),
        ('book.cellDisplay(1, 0, 2)', '21'),
        ('book.cellDisplay(0, 0, 2)', '42'),
        ('book.deleteSheet(1)', True),
        ('book.sheetCount()', 1),
        ('book.free()', None),
    ],
}
