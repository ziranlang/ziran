# Covers: stdlib.tomllib
# Calls: stdlib.tomllib.load
import tomllib
from io import BytesIO

for s in ['λ', 'café', '🐍']:
    text = 'a="' + s + '"'
    raw = text.encode(encoding='utf-8', errors='strict')
    print(tomllib.load(BytesIO(raw)), raw.decode('utf-8') == text)
for data in [b'v="\xff"', b'v="\xc0\x80"', b'v="\xf0\x9f']:
    try:
        tomllib.load(BytesIO(data))
    except UnicodeDecodeError:
        print('invalid UTF-8')
