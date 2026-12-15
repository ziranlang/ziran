# Covers: stdlib._json stdlib.json
import _json
import json
from _json import scanstring

for text in ['a"b\\\n', 'café 🐍', '\x00\x0b\x1f\x7f', '\b\f\r\t\n', '']:
    print(repr(_json.encode_basestring(text)), repr(_json.encode_basestring_ascii(text)))
    print(scanstring(json.dumps(text), 1))
    print(scanstring(json.dumps(text, ensure_ascii=False), 1))
print(scanstring('🐍"hello"tail', 2))
print(scanstring('"hi\nx"', 1, False))
print(scanstring('"hi\nx"', 1, []))
for text, start in [('abc', 0), ('"hi\nx"', 1), ('\n"🐍\\z"', 2), ('"abc', 1), ('"\\u123"', 1)]:
    try:
        scanstring(text, start)
    except json.JSONDecodeError as e:
        print(str(e), e.pos, e.lineno, e.colno, e.doc == text)
try:
    scanstring('"ok"', -1)
except ValueError as e:
    print(str(e))
try:
    scanstring('"\\?"', 1)
except ValueError as e:
    print(type(e).__name__)
for source in ['"\\udc0d"', '"\\ud83d"', '"\\ud83d\\udc0d"', '"a\\ud83dX"']:
    text, index = scanstring(source, 1)
    print(repr(text), _json.encode_basestring_ascii(text), len(text), ord(text[0]), index)
