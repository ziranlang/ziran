"""PostgreSQL bytea and UTF-8 client operations."""
CASES = {
    'libpq/libpq': [
        ('m.PQescapeBytea([65, 39, 0, 255])', "A''\\\\000\\\\377"),
        ('decoded = m.PQunescapeBytea("\\\\x00ff41")', None),
        ('decoded[0]', 0), ('decoded[1]', 255), ('decoded[2]', 65),
        ('m.PQmblen("😀", 6)', 4), ('m.PQmblenBounded("", 6)', 0),
    ],
}
