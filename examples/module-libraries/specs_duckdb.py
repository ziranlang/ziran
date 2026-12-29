"""DuckDB C client conversions and validity mask reads."""
FIXTURES = {'duckdb/duckdb': ['modules/duckdb/duckdb.h', 'modules/time/gregorian.h']}
CASES = {
    'duckdb/duckdb': [
        ('m.dateDays(2000, 2, 29)', 11016),
        ('m.timeMicros(1, 2, 3, 456)', 3723000456),
        ('m.timestampDays(-1)', -1),
        ('m.hugeHigh(-42)', -1),
        ('m.rowValid(5, 1)', False),
        ('m.rowValid(5, 2)', True),
    ],
}
