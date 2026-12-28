# Covers: stdlib.unicodedata
import unicodedata as u

for db in (u, u.ucd_3_2_0):
    print(db.unidata_version)
    for ch in 'A\0\u0301(ß\u06f8²⅜\u0f33中\ufb01𝟜😀\U0002ebf0\U0010ffff':
        print(ord(ch), db.category(ch), db.bidirectional(ch), db.combining(ch),
              db.east_asian_width(ch), db.mirrored(ch), db.decomposition(ch),
              db.decimal(ch, None), db.digit(ch, -1), db.numeric(ch, 'missing'))
    for operation in (db.decimal, db.digit, db.numeric, db.category, db.decomposition):
        for bad in ('z', 'xy', 10):
            try:
                print(operation(bad))
            except (ValueError, TypeError) as exc:
                print(type(exc).__name__, str(exc))
