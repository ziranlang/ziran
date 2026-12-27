# Covers: stdlib.codecs.getreader stdlib.codecs.getwriter
import codecs
import io
for encoding in ('utf8', 'latin-1', 'ascii'):
    for text in ('a\r\nbc\rd\nef', '🌍\nsecond\nthird\nlast', 'a\u0085b\u2028c'):
        raw = io.BytesIO()
        writer = codecs.getwriter(encoding)(raw, 'replace')
        writer.write(text)
        writer.seek(0)
        reader = codecs.getreader(encoding)(raw)
        print(repr(reader.readline()), repr(reader.readline(1)), reader.readlines(keepends=False))
        print(reader.seek(0), reader.read(1, 2), reader.read(0), reader.read())
    raw = io.BytesIO(b'a\nb\nc')
    with codecs.getreader(encoding)(raw) as reader:
        print(list(reader))
    print(raw.closed)
