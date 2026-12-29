"""MySQL client utilities shared by all six frontends."""

CASES = {
    'mysql/mysql': [
        ('m.mysql_hex_string("é😀")', 'C3A9F09F9880'),
        ('m.mysql_escape_string("é😀\'s")', "é😀\\'s"),
        ('m.mysql_hex_string("")', ''),
    ],
}
